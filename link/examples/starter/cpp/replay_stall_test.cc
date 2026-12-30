// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/replay_stall_test.cc The replay of the two starter
 * devices ends with finish() (C++) or thermo_link_finish_replay_readings (C). When the
 * reply cannot go out at that moment, the replay must still end Ok with every item, in a
 * few turns and far before the deadline of the call (10 s): nothing may wait for the
 * deadline. The scenes run on a wire in memory with a clock the test moves (no sleep).
 * The host's acknowledgement of the device's reply to ConfigureReporting is lost, so that
 * this reply holds the channel and a transmit slot until it is sent again (about 400 ms
 * later). Then, in the first scene, a second ConfigureReporting is answered first (its
 * reply is refused and kept) and the replay finishes after it; in the second, the replay
 * finishes first (its finish is refused and kept) and the second reply comes after it.
 * @ingroup link_examples */
#include <gtest/gtest.h>

#include "replay_rig.hpp"

namespace {

using starter_test::CDevice;
using starter_test::CppDevice;
using starter_test::DeviceUnderTest;
using starter_test::Scene;
using tpp::link::Rpc;
using tpp::link::Status;

/// Turns (milliseconds) within which a scene must end: the lost acknowledgement is waited
/// for about 400 ms; the deadline of the replay call is 10000.
constexpr int kBound = 1000;

/// The limits of the C++ device with one entry for kept replies: the entry that the
/// replay's finish needs is the one that the second reply holds.
inline constexpr tpp::link::Limits kOneEntry = [] {
  tpp::link::Limits l = starter::kLimits;
  l.parked = 1;
  return l;
}();

/// The device has answered ConfigureReporting(100) and the host's acknowledgement of the
/// reply is lost: the reply holds channel 2 and a transmit slot of the device.
void LoseTheFirstAck(Scene& s) {
  ASSERT_TRUE(s.Open());
  ASSERT_EQ(s.Configure(100), Status::Ok);
  s.Turn(2);          // the device replies; the host acknowledges the reply...
  s.LoseHostUnits();  // ...and the acknowledgement is lost
  ASSERT_EQ(s.configured(), 1);
}

/// What every scene must end with: the replay Ok with all its items, once; both
/// ConfigureReporting calls Ok; none refused. before is Finished() when the replay was
/// called.
void ExpectEnded(Scene& s, int count, std::uint32_t before) {
  EXPECT_TRUE(s.Until([&] { return s.replay_done(); }, kBound))
      << "the replay hangs: " << s.items() << " of " << count << " items, finished "
      << s.device().Finished() - before;
  EXPECT_TRUE(s.replay_done() && s.replay_status() == Rpc::Ok);
  EXPECT_EQ(s.items(), count);
  EXPECT_EQ(s.device().Finished() - before, 1U);
  EXPECT_TRUE(s.Until([&] { return s.configured() == 2; }, kBound));
  EXPECT_EQ(s.refused(), 0);
}

/// Unary reply kept first, then the finish: the second ConfigureReporting is kept (C++:
/// the entry; C: a slot), then the replay of count items ends. The finish is refused: no
/// slot, no entry.
void KeptReplyThenFinish(DeviceUnderTest& d, int count) {
  Scene s(d);
  LoseTheFirstAck(s);
  ASSERT_EQ(s.Configure(101), Status::Ok);
  s.Turn(2);
  EXPECT_NE(d.Parked(), 0);  // 1 for the C++ device, -1 (not counted) for the C device
  const std::uint32_t before = d.Finished();
  ASSERT_EQ(s.Replay(count), Status::Ok);
  ExpectEnded(s, count, before);
  EXPECT_LT(s.done_turn(), s.turns() - 300)
      << "the replay waited for the lost acknowledgement";
  printf(
      "  kept reply, then finish, %d items: replay ended at turn %d, ConfigureReporting "
      "by turn %d, busy %u\n",
      count, s.done_turn(), s.turns(), d.Busy());
}

/// Finish kept first, then the reply: the replay of count (1 or 2) items is called, and a
/// second ConfigureReporting reaches the device in the same turn, behind it.
void FinishThenKeptReply(DeviceUnderTest& d, int count) {
  Scene s(d);
  LoseTheFirstAck(s);
  const std::uint32_t before = d.Finished();
  ASSERT_EQ(s.Replay(count), Status::Ok);
  s.HostTurn();
  ASSERT_EQ(s.Configure(101), Status::Ok);
  s.HostTurn();
  s.Turn(1);  // the device takes both requests in this turn, the replay first
  ExpectEnded(s, count, before);
  EXPECT_LT(s.done_turn(), s.turns() - 300)
      << "the replay waited for the lost acknowledgement";
  printf(
      "  finish, then kept reply, %d items: replay ended at turn %d, ConfigureReporting "
      "by turn %d, busy %u\n",
      count, s.done_turn(), s.turns(), d.Busy());
}

TEST(ReplayStall, CppOneEntryKeptReplyThenFinish) {
  for (const int count : {1, 2, 3, 5, 6}) {
    CppDevice<kOneEntry> d;
    KeptReplyThenFinish(d, count);
  }
}
TEST(ReplayStall, CppStarterLimitsKeptReplyThenFinish) {
  for (const int count : {1, 2, 3, 5, 6}) {
    CppDevice<starter::kLimits> d;
    KeptReplyThenFinish(d, count);
  }
}
TEST(ReplayStall, CKeptReplyThenFinish) {
  for (const int count : {1, 2, 3, 5, 6}) {
    CDevice d;
    KeptReplyThenFinish(d, count);
  }
}
TEST(ReplayStall, CppOneEntryFinishThenKeptReply) {
  for (const int count : {1, 2}) {
    CppDevice<kOneEntry> d;
    FinishThenKeptReply(d, count);
  }
}
TEST(ReplayStall, CppStarterLimitsFinishThenKeptReply) {
  for (const int count : {1, 2}) {
    CppDevice<starter::kLimits> d;
    FinishThenKeptReply(d, count);
  }
}
TEST(ReplayStall, CFinishThenKeptReply) {
  for (const int count : {1, 2}) {
    CDevice d;
    FinishThenKeptReply(d, count);
  }
}

}  // namespace
