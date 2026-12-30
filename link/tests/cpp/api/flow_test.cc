// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/api/flow_test.cc Flow: WOULD_BLOCK and the can-send event, a unit
 * the transport refuses, ping, close, and the session lost (every way the tests can
 * reach). @ingroup link_tests */
#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/support/features.h"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {
namespace {

constexpr Topic<Reading> kAck1{.id = 32, .channel = 1, .acknowledged = true};
constexpr Topic<Reading> kBest{.id = 33, .channel = 1};
constexpr Method<Interval, Interval> kSet{.id = 34, .channel = 2};

/// What the test saw on one end.
struct Seen {
  std::vector<Event> events;  ///< Every event.
  std::vector<Rpc> results;   ///< Final statuses.
  int readings = 0;           ///< Readings handled.
  /// How many events of this code were seen.
  int Count(Ev code) const {
    int n = 0;
    for (const Event& e : events) {
      n += e.code == code ? 1 : 0;
    }
    return n;
  }
  /// The argument of the first event of this code, or -1.
  int Arg(Ev code) const {
    for (const Event& e : events) {
      if (e.code == code) {
        return e.arg;
      }
    }
    return -1;
  }
};

TEST(Flow, WouldBlockThenCanSend) {
  Pair<> p;
  Seen sb, sa;
  ASSERT_TRUE(p.Open());
  p.b.on_event([&sb](const Event& e) { sb.events.push_back(e); });
  p.a.on(kAck1, [&sa](const Reading&) { ++sa.readings; });
  EXPECT_ST(p.b.publish(kAck1, Reading{}, p.now), Ok);
  EXPECT_ST(p.b.publish(kAck1, Reading{}, p.now),
            WouldBlock);  // one acknowledged message in flight per channel
  EXPECT_EQ(sb.Count(Ev::CanSend), 0);
  p.Settle();
  EXPECT_EQ(sb.Count(Ev::CanSend), 1);
  EXPECT_ST(p.b.publish(kAck1, Reading{}, p.now),
            Ok);  // the application retries after the event
  p.Settle();
  EXPECT_EQ(sa.readings, 2);
}

TEST(Flow, BestEffortHoldsATxSlotUntilTheTransportTakesIt) {
  Pair<> p;
  ASSERT_TRUE(p.Open());
  p.pb.budget = 0;  // the stack takes nothing
  EXPECT_ST(p.b.publish(kBest, Reading{}, p.now), Ok);
  EXPECT_ST(p.b.publish(kBest, Reading{}, p.now), Ok);
  p.Step();  // the first unit is taken from the core and kept by pump; the second waits
             // in its slot
  EXPECT_GT(p.pb.refused, 0);
  EXPECT_ST(p.b.publish(kBest, Reading{}, p.now), Ok);  // the freed slot
  EXPECT_ST(
      p.b.publish(kBest, Reading{}, p.now),
      WouldBlock);  // both slots hold a message: a slow transport shows as WouldBlock
  p.pb.budget = -1;
  p.Settle();
  EXPECT_ST(p.b.publish(kBest, Reading{}, p.now), Ok);
}

TEST(Flow, ARefusedUnitIsKeptAndSentOnceInOrder) {
  Pair<> p;
  const Seen sa;
  std::vector<std::int32_t> got;
  ASSERT_TRUE(p.Open());
  p.a.on(kBest, [&got](const Reading& r) { got.push_back(r.centi_c); });
  p.pb.budget = 0;
  EXPECT_ST(p.b.publish(kBest, Reading{.centi_c = 1, .uptime_s = 0}, p.now), Ok);
  const std::uint64_t again = p.b.pump(p.pb, p.now);
  EXPECT_EQ(again, p.now + 1);  // come back soon: a unit is waiting
  EXPECT_TRUE(got.empty());
  EXPECT_ST(p.b.publish(kBest, Reading{.centi_c = 2, .uptime_s = 0}, p.now), Ok);
  p.pb.budget = -1;
  p.Settle();
  ASSERT_EQ(got.size(), 2U);
  EXPECT_EQ(got[0], 1);
  EXPECT_EQ(got[1], 2);
}

TEST(Flow, PumpReturnsTheNextDeadline) {
  Pair<> p;
  ASSERT_TRUE(p.Open());
  const std::uint64_t t = p.b.pump(p.pb, p.now);
  EXPECT_GT(t, p.now);
  EXPECT_EQ(t, p.b.next_deadline());
}

TEST(Flow, PingGetsItsFinalStatus) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(p.a.ping([&s](Rpc r) { s.results.push_back(r); }, p.now), Ok);
  EXPECT_ST(p.a.ping([&s](Rpc r) { s.results.push_back(r); }, p.now),
            WouldBlock);  // one at a time
  p.Settle();
  ASSERT_EQ(s.results.size(), 1U);
  EXPECT_TRUE(s.results[0] == Rpc::Ok);
}

TEST(Flow, CloseLosesTheSessionOnTheOtherEndAndFailsItsCalls) {
  TPP_SKIP_WITHOUT_CALLS();
  Pair<> p;
  Seen sb;
  ASSERT_TRUE(p.Open());
  p.a.serve(kSet, [](const Interval&, Reply<Interval>) -> Status {
    return Status::Ok;
  });  // never answers
  p.b.on_event([&sb](const Event& e) { sb.events.push_back(e); });
  Result<Call> c = p.b.call(
      kSet, Interval{1}, 5000,
      [&sb](const Outcome<Interval>& o) { sb.results.push_back(o.status); }, p.now);
  ASSERT_TRUE(c);
  p.Run(20);
  EXPECT_ST(p.a.close(0, p.now), Ok);
  p.Run(20);
  EXPECT_TRUE(p.a.state() == State::Closed);
  EXPECT_EQ(sb.Arg(Ev::Lost), TPP_LINK_LOST_CLOSE);
  ASSERT_EQ(sb.results.size(), 1U);
  EXPECT_TRUE(sb.results[0] == Rpc::Unavailable);
  EXPECT_FALSE(c.value().pending());
  EXPECT_TRUE(p.b.state() ==
              State::Hello);  // the transport is up: b starts the handshake again
}

TEST(Flow, TransportDownFailsAcknowledgedPublishesAndCalls) {
  TPP_SKIP_WITHOUT_CALLS();
  Pair<> p;
  Seen sb;
  ASSERT_TRUE(p.Open());
  p.pa.drop_all = true;  // a never answers
  p.b.on(kAck1, [](const Reading&) {});
  const Result<Call> c = p.b.call(
      kSet, Interval{1}, 5000,
      [&sb](const Outcome<Interval>& o) { sb.results.push_back(o.status); }, p.now);
  EXPECT_ST(
      p.b.publish(kAck1, Reading{}, p.now, [&sb](Rpc r) { sb.results.push_back(r); }),
      Ok);
  p.Run(5);
  EXPECT_TRUE(sb.results.empty());
  p.pb.up = false;  // pump sees the falling edge and calls down
  p.Run(5);
  EXPECT_TRUE(p.b.state() == State::Closed);
  ASSERT_EQ(sb.results.size(), 2U);
  EXPECT_TRUE(sb.results[0] == Rpc::Unavailable);
  EXPECT_TRUE(sb.results[1] == Rpc::Unavailable);
}

TEST(Flow, RetriesExhaustedIsTheSessionLostPath) {
  const Timers fast{.ack_timeout_ms = 20, .retries = 1};
  Pair<> p(MakeConfig(4, 0xBEEF, fast), MakeConfig(4, 0xBEEF, fast));
  Seen sb;
  ASSERT_TRUE(p.Open());
  p.b.on_event([&sb](const Event& e) { sb.events.push_back(e); });
  p.pa.drop_all = true;  // a hears b but says nothing
  EXPECT_ST(
      p.b.publish(kAck1, Reading{}, p.now, [&sb](Rpc r) { sb.results.push_back(r); }),
      Ok);
  p.Run(400);
  EXPECT_EQ(sb.Arg(Ev::Lost), TPP_LINK_LOST_RETRIES);
  ASSERT_TRUE(sb.results.size() >= 1U);
  EXPECT_TRUE(sb.results[0] == Rpc::Unavailable);
  p.pa.drop_all = false;  // the link heals: the handshake restarts by itself and the
                          // session opens again
  p.Run(5000);
  EXPECT_TRUE(p.a.state() == State::Open && p.b.state() == State::Open);
}

TEST(Flow, MtuChangedIsBoundedByTheLimits) {
  Pair<> p;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(p.a.mtu_changed(21, p.now), InvalidArgument);  // Limits::mtu is 20
  EXPECT_ST(p.a.mtu_changed(20, p.now), Ok);
  EXPECT_ST(p.a.mtu_changed(19, p.now), InvalidArgument);  // the C core's own minimum
}

}  // namespace
}  // namespace tpp_test
