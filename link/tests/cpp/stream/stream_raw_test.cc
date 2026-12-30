// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/stream/stream_raw_test.cc The four sends of streaming calls at
 * the level of bytes (spec.md section 7.7): LinkBase::send_item, end, send_ritem and
 * consume, their local results, the credit and the events that follow. A unary method
 * stands in for a streaming one, since the core does not know method classes. The typed
 * layer is stream_call_test.cc. @ingroup link_tests */
#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/support/features.h"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {
namespace {

constexpr Method<Interval, Interval> kSet{.id = 33, .channel = 2};
constexpr std::byte kBytes[3] = {std::byte{1}, std::byte{2}, std::byte{3}};

/// kLimits with another window.
constexpr Limits WithWindow(std::uint32_t w) {
  Limits l = kLimits;
  l.stream_window = w;
  return l;
}

/// What the test saw.
struct Seen {
  std::vector<Event> events;  ///< Every event of one end.
  std::vector<Rpc> ends;      ///< The ends of the calls.
  /// How many events of this code.
  int Count(Ev c) const {
    int n = 0;
    for (const Event& e : events) {
      n += e.code == c ? 1 : 0;
    }
    return n;
  }
  /// The first event of this code, or one with arg -1.
  Event First(Ev c) const {
    for (const Event& e : events) {
      if (e.code == c) {
        return e;
      }
    }
    return Event{c, -1, -1};
  }
};

/// Records the end of a call.
struct Done {
  Seen* s;  ///< The record.
  /// Records the status.
  void operator()(const Outcome<Interval>& o) const {
    s->ends.push_back(o.status);
  }
};

/// A pair that is open, a call of b to a that a keeps without answering, and what each
/// end saw.
template <Limits L = kLimits> struct Rigged {
  /// Opens the session and starts the call.
  Rigged() {
    p.a.on_event([this](const Event& e) { sa.events.push_back(e); });
    p.b.on_event([this](const Event& e) { sb.events.push_back(e); });
    p.a.serve(kSet, [this](const Interval&, Reply<Interval> r) -> Status {
      kept.push_back(r.call_id());
      return Status::Ok;
    });
    opened = p.Open();
    Result<Call> r = p.b.call(kSet, Interval{1}, 60000, Done{&sb}, p.now);
    started = static_cast<bool>(r);
    if (started) {
      call = std::move(r.value());
    }
  }
  Pair<L> p;                             ///< The two links.
  Seen sa, sb;                           ///< What a and b saw.
  Call call;                             ///< The call of b.
  std::vector<std::uint32_t> kept;       ///< Call ids that a was given.
  bool opened = false, started = false;  ///< The steps worked.
};

TEST(StreamRaw, WithoutTheFeatureEveryFunctionIsUnsupported) {
  TPP_SKIP_WITH_STREAMING();
  Pair<> p;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(p.a.send_item(1, kBytes, p.now), Unsupported);
  EXPECT_ST(p.a.end(1, p.now), Unsupported);
  EXPECT_ST(p.a.send_ritem(1, kBytes, p.now), Unsupported);
  EXPECT_ST(p.a.consume(Side::Callee, 1, 1, p.now), Unsupported);
}

TEST(StreamRaw, ACallThatIsNotOpenIsNotFoundAndAnEmptyConsumeIsInvalid) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(p.a.send_item(9, kBytes, p.now), NotFound);
  EXPECT_ST(p.a.end(9, p.now), NotFound);
  EXPECT_ST(p.a.send_ritem(9, kBytes, p.now), NotFound);
  EXPECT_ST(p.a.consume(Side::Caller, 9, 1, p.now), NotFound);
  EXPECT_ST(p.a.consume(Side::Callee, 9, 1, p.now), NotFound);
  EXPECT_ST(p.a.consume(Side::Callee, 9, 0, p.now),
            InvalidArgument);  // n = 0 is judged first
}

TEST(StreamRaw, TheRequestHoldsThePositionSoAnItemWaitsForTheCanSendEvent) {
  TPP_SKIP_WITHOUT_STREAMING();
  TPP_SKIP_WITHOUT_CALLS();
  Rigged<> r;
  ASSERT_TRUE(r.opened && r.started);
  const std::uint32_t id = r.call.id();
  EXPECT_ST(r.p.b.send_item(id, kBytes, r.p.now),
            WouldBlock);  // the REQUEST is in flight on the channel
  EXPECT_ST(r.p.b.end(id, r.p.now), WouldBlock);
  EXPECT_EQ(r.sb.Count(Ev::CanSend), 0);
  r.p.Settle();
  EXPECT_GE(r.sb.Count(Ev::CanSend), 1);
  EXPECT_ST(r.p.b.send_item(id, kBytes, r.p.now), Ok);
}

TEST(StreamRaw, EndClosesTheStreamAndTheCalleeIsToldWithTheCallId) {
  TPP_SKIP_WITHOUT_STREAMING();
  TPP_SKIP_WITHOUT_CALLS();
  Rigged<> r;
  ASSERT_TRUE(r.opened && r.started);
  r.p.Settle();
  ASSERT_EQ(r.kept.size(), 1U);
  const std::uint32_t id = r.call.id();
  EXPECT_ST(r.p.b.end(id, r.p.now), Ok);
  EXPECT_ST(r.p.b.end(id, r.p.now), InvalidArgument);  // a second END
  EXPECT_ST(r.p.b.send_item(id, kBytes, r.p.now),
            InvalidArgument);  // an item after the END
  r.p.Settle();
  ASSERT_EQ(r.sa.Count(Ev::RequestEnd), 1);
  EXPECT_EQ(r.sa.First(Ev::RequestEnd).arg, static_cast<std::int32_t>(r.kept[0]));
  EXPECT_TRUE(r.sb.ends.empty());  // the call itself goes on
}

TEST(StreamRaw, AnItemNobodyTakesFailsTheCallAndAnRitemFailureIsAnEventAtTheCallee) {
  TPP_SKIP_WITHOUT_STREAMING();
  TPP_SKIP_WITHOUT_CALLS();
  Rigged<> r;
  ASSERT_TRUE(r.opened && r.started);
  r.p.Settle();
  ASSERT_EQ(r.kept.size(), 1U);
  EXPECT_ST(r.p.a.send_ritem(r.kept[0], kBytes, r.p.now),
            Ok);  // b has no item handler for it
  r.p.Settle();
  ASSERT_EQ(r.sa.Count(Ev::StreamFailed), 1);
  const Event e = r.sa.First(Ev::StreamFailed);
  EXPECT_EQ(e.arg, static_cast<std::int32_t>(r.kept[0]));
  EXPECT_EQ(e.arg2,
            static_cast<std::int32_t>(
                Rpc::Unimplemented));  // spec.md section 7.5: NO_HANDLER is UNIMPLEMENTED
  EXPECT_ST(r.p.b.send_item(r.call.id(), kBytes, r.p.now), Ok);
  r.p.Settle();
  ASSERT_EQ(r.sb.ends.size(), 1U);
  EXPECT_TRUE(r.sb.ends[0] == Rpc::Unimplemented);  // the item had no handler at a: the
                                                    // call completes with that status
}

TEST(StreamRaw, ALinkWithWindowZeroRefusesLocally) {
  TPP_SKIP_WITHOUT_STREAMING();
  TPP_SKIP_WITHOUT_CALLS();
  Rigged<WithWindow(0)> r;
  ASSERT_TRUE(r.opened && r.started);
  r.p.Settle();
  EXPECT_ST(r.p.b.send_item(r.call.id(), kBytes, r.p.now), Unsupported);
  EXPECT_ST(r.p.b.end(r.call.id(), r.p.now), Unsupported);
  ASSERT_EQ(r.kept.size(), 1U);
  EXPECT_ST(r.p.a.send_ritem(r.kept[0], kBytes, r.p.now), Unsupported);
}

TEST(StreamRaw, AnItemMustFitTheMessageSize) {
  TPP_SKIP_WITHOUT_STREAMING();
  TPP_SKIP_WITHOUT_CALLS();
  Rigged<> r;
  ASSERT_TRUE(r.opened && r.started);
  r.p.Settle();
  const std::vector<std::byte> big(257);  // max_message of the rig is 256
  EXPECT_ST(r.p.b.send_item(r.call.id(), big, r.p.now), TooLarge);
  EXPECT_ST(r.p.b.consume(Side::Caller, r.call.id(), 1, r.p.now),
            InvalidArgument);  // nothing was delivered to consume
}

}  // namespace
}  // namespace tpp_test
