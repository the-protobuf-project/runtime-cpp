// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/call/twoway_memory_test.cc Two calls in opposite directions on
 * one channel, over the memory wire of the drivers and the Connection of the factories
 * (the programs of generator.md 12.11 use this wire): the same behaviour as in
 * twoway_test.cc, which also shows the units. Here the handlers reply inside and answer
 * Busy, or keep the Reply. @ingroup link_tests */
#include "gtest/gtest.h"
#include "link/drivers/memory/memory.hpp"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {
namespace {

using namespace tpp::link;

constexpr Limits kWire{.max_packet = 244,
                       .mtu = 244,
                       .channels = 4,
                       .max_message = 256,
                       .rx_slots = 1,
                       .tx_slots = 2,
                       .max_calls = 3,
                       .handlers = 4};
/// The same limits with no parked replies: the reply that the core refuses is WouldBlock.
constexpr Limits kWireNoPark{.max_packet = 244,
                             .mtu = 244,
                             .channels = 4,
                             .max_message = 256,
                             .rx_slots = 1,
                             .tx_slots = 2,
                             .max_calls = 3,
                             .handlers = 4,
                             .parked = 0};
/// Served by B, called by A.
constexpr Method<Interval, Interval> kAskB{.id = 33, .channel = 2};
/// Served by A, called by B: the same channel, the other direction.
constexpr Method<Interval, Interval> kAskA{.id = 34, .channel = 2};

/// One side: a link on one end of the wire, what its handler does and what its call ended
/// with.
template <Limits L> struct Side {
  Storage<L> storage;  ///< The memory of the link.
  Connection conn;     ///< The link.
  /// True: the handler keeps the Reply (one at a time) and the test answers it.
  bool defer = false;
  int asked = 0;                      ///< Requests handled.
  std::vector<Status> replied;        ///< What Reply::ok returned inside the handler.
  std::vector<Reply<Interval>> kept;  ///< The replies kept when defer is true.
  std::vector<Rpc> ended;             ///< How the calls of this side ended.
  /// The handler: replies inside, answers Busy when that was refused; or keeps the Reply.
  auto Handler() {
    return [this](const Interval& req, Reply<Interval> reply) -> Status {
      ++asked;
      if (defer) {
        return kept.push_back(reply), Status::Ok;
      }
      const Status s = reply.ok(Interval{req.ms + 1});
      replied.push_back(s);
      return s ? Status::Ok : Status::Busy;
    };
  }
};

/// The callback of a call.
struct Done {
  std::vector<Rpc>* ended;  ///< Where the statuses go (Side::ended).
  /// Records the status.
  void operator()(const Outcome<Interval>& o) const {
    ended->push_back(o.status);
  }
};

/// The two sides on one wire in memory, a clock, and an open session.
template <Limits L = kWire> struct Memory {
  memory::Wire<244> wire;    ///< The wire.
  Side<L> a, b;              ///< The two sides.
  std::uint64_t now = 1000;  ///< The clock.
  /// Connects both and runs the handshake; true when both are open.
  bool Start() {
    const Config cfg{.names = {.count = 4, .digest = 0xBEEF},
                     .schema_digest = 0x1234,
                     .codecs = {Codec::Protobuf}};
    auto ra = memory::Connect(a.storage, wire.a(), cfg);
    auto rb = memory::Connect(b.storage, wire.b(), cfg);
    if (!wire.status().ok() || !ra || !rb) {
      return false;
    }
    a.conn = ra.value();
    b.conn = rb.value();
    Run(50);
    return a.conn->state() == State::Open && b.conn->state() == State::Open;
  }
  /// Runs ms milliseconds; a side that defers answers what it kept at the start of each.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; ++i, ++now) {
      for (Side<L>* s : {&a, &b}) {
        std::vector<Reply<Interval>>
            again;  // a refused reply (WouldBlock) is asked again at the next turn
        for (const Reply<Interval>& r : s->kept) {
          if (r.ok(Interval{1}) == Status::WouldBlock) {
            again.push_back(r);
          }
        }
        s->kept = again;
      }
      a.conn.pump(now);
      b.conn.pump(now);
    }
  }
  ~Memory() {
    a.conn.close();
    b.conn.close();
  }
};

/// Both sides call at the same turn, with the deadline of 500 ms, after the handlers were
/// installed.
template <Limits L> void BothCall(Memory<L>& m, Result<Call>& ca, Result<Call>& cb) {
  ASSERT_TRUE(m.a.conn->serve(kAskA, m.a.Handler()).ok());
  ASSERT_TRUE(m.b.conn->serve(kAskB, m.b.Handler()).ok());
  ca = m.a.conn->call(kAskB, Interval{1}, 500, Done{&m.a.ended}, m.now);
  cb = m.b.conn->call(kAskA, Interval{1}, 500, Done{&m.b.ended}, m.now);
  ASSERT_TRUE(ca && cb);
}

TEST(TwoWayMemory, ReplyInsideAndBusyKeepsBothCallsWaitingUntilTheirDeadlines) {
  Memory<kWireNoPark>
      m;  // a link that keeps no reply: WouldBlock, and Busy as the handler answers it
  ASSERT_TRUE(m.Start());
  Result<Call> ca = Status::Io, cb = Status::Io;
  BothCall(m, ca, cb);
  m.Run(600);
  ASSERT_EQ(m.a.ended.size(), 1U);
  ASSERT_EQ(m.b.ended.size(), 1U);
  EXPECT_TRUE(m.a.ended[0] == Rpc::DeadlineExceeded &&
              m.b.ended[0] == Rpc::DeadlineExceeded);
  EXPECT_GE(m.a.asked,
            3);  // sent again after 100 and 200 ms, each time against the other's resend
  EXPECT_GE(m.b.asked, 3);
  EXPECT_TRUE(m.a.replied[0] == Status::WouldBlock &&
              m.b.replied[0] == Status::WouldBlock);
}

TEST(TwoWayMemory, AKeptReplyAnswersBothAtOnce) {
  Memory<> m;
  ASSERT_TRUE(m.Start());
  m.a.defer = m.b.defer = true;
  Result<Call> ca = Status::Io, cb = Status::Io;
  BothCall(m, ca, cb);
  m.Run(5);
  ASSERT_EQ(m.a.ended.size(), 1U);
  ASSERT_EQ(m.b.ended.size(), 1U);
  EXPECT_TRUE(m.a.ended[0] == Rpc::Ok && m.b.ended[0] == Rpc::Ok);
  EXPECT_EQ(m.a.asked + m.b.asked, 2);
}

TEST(TwoWayMemory, AReplyInsideIsKeptByTheLinkAndBothCallsEndOk) {
  Memory<> m;  // Limits::parked is 1: the refused reply is kept, the handler answers Ok
               // and keeps nothing
  ASSERT_TRUE(m.Start());
  Result<Call> ca = Status::Io, cb = Status::Io;
  BothCall(m, ca, cb);
  m.Run(5);
  ASSERT_EQ(m.a.ended.size(), 1U);
  ASSERT_EQ(m.b.ended.size(), 1U);
  EXPECT_TRUE(m.a.ended[0] == Rpc::Ok && m.b.ended[0] == Rpc::Ok);
  EXPECT_EQ(m.a.asked + m.b.asked, 2);  // no Busy, no resend
  EXPECT_TRUE(m.a.replied[0] == Status::Ok && m.b.replied[0] == Status::Ok);
  EXPECT_EQ(m.a.conn->parked_replies() + m.b.conn->parked_replies(),
            0U);  // and nothing is left kept
}

}  // namespace
}  // namespace tpp_test
