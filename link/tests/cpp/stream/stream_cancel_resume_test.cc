// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/cpp/stream/stream_cancel_resume_test.cc After a streaming call is cancelled, what comes next goes through: the items of a new call, a unary call and a publish on the same channel, within a few
 * turns, whatever the cancel caught (spec.md sections 6.7, 7.4, 7.7: a REQUEST in flight, an ITEM queued or in flight, no credit, an END in flight).
 * Two rules for the loop that drives it, which this file pins. (1) The caller's loop pumps BOTH ends between a WouldBlock and the next try: the position of
 * the channel is freed by the peer's ACK of the item and of the CANCEL, so a loop that pumps only its own link waits for ever, with or without a cancel;
 * the clock may stand still. (2) The callee's application drops what it kept (keep) of a call when its handler is told Step::Ended or when it
 * answers the call: consume of a call that is over answers NotFound (spec.md 7.7 rule 2), and a count that still holds such an item makes every consume of
 * the next call InvalidArgument, so no grant goes out and the sender waits at its window for ever. That count, not the link, was the stall of the run-time test of
 * the generated Push.
 * Two links over the memory wire (the Connection of the factories), window 2, one channel for all. @ingroup link_tests */
#include <cstdint>
#include <functional>
#include <optional>

#include "link/drivers/memory/memory.hpp"
#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {
namespace {

constexpr Limits kL{
    .max_packet = 244, .mtu = 244, .channels = 4, .max_message = 256, .rx_slots = 1, .tx_slots = 2, .max_calls = 3, .handlers = 4, .stream_window = 2};
constexpr Method<Interval, Interval> kPlain{.id = 35, .channel = 1};            ///< A unary call on the channel of the stream.
constexpr Topic<Reading> kTopic{.id = 33, .channel = 1, .acknowledged = true};  ///< An acknowledged publish on the same channel.

/// What the cancel catches.
enum class At : std::uint8_t {
  Request,
  ItemQueued,
  ItemInFlight,
  NoCredit,
  EndInFlight
};
/// Which links a turn pumps, and whether the clock moves.
enum class Turns : std::uint8_t {
  Both,
  BothFrozen,
  CallerAlone,
  CallerAloneFrozen
};

/// The two ends, the callee's application (it keeps every item of the stream) and the turns.
struct World {
  memory::Wire<244> wire;                     ///< The wire.
  Storage<kL> sd, sh;                         ///< The memory of the callee and of the caller.
  Connection dev, host;                       ///< The two links.
  std::uint64_t now = 1000;                   ///< The clock.
  std::uint32_t call = 0, held = 0, sum = 0;  ///< The callee's latest call, the items it kept of it, their sum.
  bool drop_at_ended = true, taking = true;   ///< Rule (2): forget the kept items at Step::Ended; the application takes at all.
  std::vector<Status> refused;                ///< What consume answered when it was not Ok.
  /// Connects both ends, opens the session and installs the callee's handlers; false when anything failed.
  bool Start() {
    const Config cfg{.names = {.count = 4, .digest = 0xBEEF}, .schema_digest = 0x1234, .codecs = {Codec::Protobuf}};
    auto a = memory::Connect(sd, wire.a(), cfg);
    auto b = memory::Connect(sh, wire.b(), cfg);
    if (!wire.status().ok() || !a || !b) {
      return false;
    }
    dev = a.value(), host = b.value();
    for (int i = 0; i < 100; ++i) {
      ++now, dev.pump(now), host.pump(now);
    }
    const auto handler = [this](Incoming<Interval>& in, Reply<Interval> reply) -> Status {
      if (in.step == Step::Start) {
        call = in.call_id, sum = 0;
      }
      if (in.step == Step::Item) {
        ++held, call = in.call_id, sum += in.value->ms, in.keep();  // the count of the application: items kept, not yet taken
      }
      if (in.step == Step::Ended && drop_at_ended && in.call_id == call) {
        held = 0;  // consume would say NotFound for these
      }
      if (in.step != Step::End) {
        return Status::Ok;
      }
      held = 0;  // the reply ends the call at this side: what is kept is not owed any more (consume would say NotFound)
      return reply.ok(Interval{sum});
    };
    return dev->state() == State::Open && host->state() == State::Open && dev->serve(kSum, handler).ok() &&
           dev->serve(kPlain, [](const Interval& q, Reply<Interval> r) -> Status { return r.ok(Interval{q.ms + 1}); }).ok() &&
           dev->on(kTopic, [](const Reading&) -> Status { return Status::Ok; }).ok();
  }
  /// One turn: the application takes what it kept, then the links are pumped as t says.
  void Turn(Turns t) {
    if (taking && held != 0) {
      const Status s = dev->consume(Side::Callee, call, held, now);
      if (s.ok()) {
        held = 0;
      } else {
        refused.push_back(s);
      }
    }
    if (t == Turns::Both || t == Turns::CallerAlone) {
      ++now;
    }
    if (t == Turns::Both || t == Turns::BothFrozen) {
      dev.pump(now);
    }
    host.pump(now);
  }
  /// Turns until done() or n turns; the number of turns taken (n when done() did not come).
  int Until(Turns t, const std::function<bool()>& done, int n = 200) {
    int i = 0;
    for (; i < n && !done(); ++i) {
      Turn(t);
    }
    return i;
  }
  /// Closes both ends before the wire goes.
  ~World() {
    host.close(), dev.close();
  }
};

/// Starts call 1 of kSum and cancels it where `at` says. The callee's application takes nothing until the cancel was made and then lag more turns: with 0
/// it may take the item of the cancelled call before the CANCEL arrives, with 10 it is slow, as a consumer is, and the call is gone when it does.
void CancelAt(World& w, At at, int lag) {
  w.taking = false;
  auto r = w.host->call(kSum, 60000, [](const Outcome<Interval>&) {}, w.now);
  ASSERT_TRUE(r);
  RequestStreamCall<Interval>& c = r.value();
  const auto settle = [&w] { w.Until(Turns::Both, [] { return false; }, 5); };
  if (at != At::Request) {
    settle();  // the REQUEST is delivered and acknowledged
  }
  if (at == At::NoCredit) {
    for (std::uint32_t i = 1; i <= 2; ++i) {
      EXPECT_ST(c.send(Interval{i}, w.now), Ok);
      settle();
    }
    EXPECT_ST(c.send(Interval{3}, w.now), WouldBlock);  // the window of 2 is used: waiting for credit
  } else if (at != At::Request) {
    EXPECT_ST(c.send(Interval{1}, w.now), Ok);
  }
  if (at == At::EndInFlight) {
    settle();
    EXPECT_ST(c.end(w.now), Ok);
  }
  if (at == At::Request || at == At::ItemInFlight || at == At::EndInFlight) {
    w.host.pump(w.now);  // a packet left, the callee has not seen it
  }
  EXPECT_ST(c.cancel(w.now), Ok);
  w.Until(Turns::Both, [] { return false; }, lag);
  w.taking = true;
}

/// How far the next work got: the turns of each part (-1: not within 200), the items sent, how the call ended and its reply.
struct Next {
  int call = -1, unary = -1, publish = -1;  ///< Turns until the stream call is done, a unary call is done, an acknowledged publish is done.
  std::uint32_t sent = 0, sum = 0;          ///< Items accepted; the reply of the stream call.
  Rpc status = Rpc::Unknown;                ///< How the stream call ended.
};

/// A new stream call (items 1..6, END, the reply), then a unary call, then a publish, each retried on WouldBlock as a hand-written loop does.
Next RunNext(World& w, Turns t) {
  Next n;
  struct Flags {
    bool done = false, ended = false, unary = false, pub = false, asked = false;
  } f;
  std::optional<RequestStreamCall<Interval>> c;
  int turns = w.Until(t, [&] {
    if (!c) {
      auto r = w.host->call(kSum, 60000, [&n, &f](const Outcome<Interval>& o) { f.done = true, n.status = o.status, n.sum = o.value.ms; }, w.now);
      if (r) {
        c.emplace(std::move(r.value()));  // WouldBlock while the cancelled call's CANCEL holds the channel
      }
      return false;
    }
    if (n.sent < 6 && c->send(Interval{n.sent + 1}, w.now).ok()) {
      ++n.sent;
    }
    if (n.sent == 6 && !f.ended) {
      f.ended = c->end(w.now).ok();
    }
    return f.done;
  });
  if (!f.done) {
    return n;
  }
  n.call = turns;
  std::optional<Result<Call>> u;
  turns = w.Until(t, [&] {
    if (!u || !*u) {
      u = w.host->call(kPlain, Interval{1}, 500, [&f](const Outcome<Interval>&) { f.unary = true; }, w.now);
    }
    return f.unary;
  });
  if (!f.unary) {
    return n;
  }
  n.unary = turns;
  n.publish = w.Until(t, [&] {
    if (!f.asked) {
      f.asked = w.host->publish(kTopic, Reading{1, 2}, w.now, [&f](Rpc) { f.pub = true; }).ok();
    }
    return f.pub;
  });
  n.publish = f.pub ? n.publish : -1;
  return n;
}

TEST(StreamCancelResume, TheNextWorkGoesThroughWheneverTheCancelCaughtTheCall) {
  TPP_SKIP_WITHOUT_STREAMING();
  for (const At at : {At::Request, At::ItemQueued, At::ItemInFlight, At::NoCredit, At::EndInFlight}) {
    for (const Turns t : {Turns::Both, Turns::BothFrozen}) {
      for (const int lag : {0, 10}) {
        World w;
        ASSERT_TRUE(w.Start());
        CancelAt(w, at, lag);
        const Next n = RunNext(w, t);
        const int where = static_cast<int>(at) * 100 + static_cast<int>(t) * 10 + lag;
        EXPECT_TRUE(n.status == Rpc::Ok && n.sum == 21 && n.sent == 6) << where;
        EXPECT_TRUE(n.call > 0 && n.call < 100 && n.unary > 0 && n.unary < 20 && n.publish > 0 && n.publish < 20) << where;  // a few turns
      }
    }
  }
}

TEST(StreamCancelResume, AnUnpumpedPeerStopsTheCallerWithOrWithoutACancel) {
  TPP_SKIP_WITHOUT_STREAMING();
  for (const Turns t : {Turns::CallerAlone, Turns::CallerAloneFrozen}) {
    World w;
    ASSERT_TRUE(w.Start());
    CancelAt(w, At::ItemInFlight, 0);
    Next n = RunNext(w, t);
    EXPECT_TRUE(n.call == -1 && n.sent == 0);  // the CANCEL cannot leave until the item is acknowledged, and the peer is not pumped: WouldBlock
    n = RunNext(w, Turns::Both);               // the same loop with the peer pumped goes through
    EXPECT_TRUE(n.status == Rpc::Ok && n.sum == 21);
    World fresh;  // the control: no cancel at all
    ASSERT_TRUE(fresh.Start());
    n = RunNext(fresh, t);
    EXPECT_TRUE(n.call == -1 && n.sent == 0);  // the REQUEST is never acknowledged, so the first item is WouldBlock for ever
  }
}

TEST(StreamCancelResume, AKeptItemOfACancelledCallMustBeDroppedAtStepEnded) {
  TPP_SKIP_WITHOUT_STREAMING();
  World w;
  ASSERT_TRUE(w.Start());
  w.drop_at_ended = false;  // the application keeps counting the item of the call that was cancelled
  CancelAt(w, At::ItemInFlight, 10);
  const Next n = RunNext(w, Turns::Both);
  EXPECT_TRUE(n.call == -1 && n.sent == 2);  // the window of 2 is full and no grant comes: WouldBlock for 200 turns
  ASSERT_GE(w.refused.size(), 2U);
  EXPECT_TRUE(w.refused.front() == Status::NotFound);        // the item of the cancelled call, asked again every turn until the new call's first item
  EXPECT_TRUE(w.refused.back() == Status::InvalidArgument);  // then that item plus those of the new call: more than the new call delivered
}

}  // namespace
}  // namespace tpp_test
