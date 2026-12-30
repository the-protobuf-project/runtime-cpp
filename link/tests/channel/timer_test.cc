// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/channel/timer_test.cc The retransmission timer of the channel layer (spec.md section 6.4): both modes, the retries, the loss of the session, and the effect of
 * progress ACKs (section 6.3). @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/channel/fake_messages.h"
#include "link/tests/channel/timer_rig.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {

TEST(Timer, ProgressAckModeBacksOffFrom400msToTheCapAndLosesTheSessionAfterFiveRetries) {
  ResetApp();
  RigConfig c;
  c.flags = kLossy;
  Rig r(c);
  r.Open();
  EXPECT_EQ(r.Ping(), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "120101");
  r.At(1000 + 399);
  EXPECT_EQ(r.Tx(), "-");
  const std::uint64_t at[5] = {1400, 2200, 3800, 7000, 10200};  // the timeouts 400, 800, 1600, 3200, 3200
  for (std::uint32_t i = 0; i < 5; ++i) {
    r.At(at[i]);
    EXPECT_EQ(r.Tx(), "120101");
    EXPECT_EQ(r.Tx(), "-");
  }
  EXPECT_COUNT(r, retransmits, 5U);
  r.At(13400 - 1);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  r.At(13400);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.results[0].status, static_cast<std::uint32_t>(TPP_LINK_STATUS_UNAVAILABLE));
  ASSERT_TRUE(!(r.seen.empty()));
  EXPECT_EQ(r.seen.back().code, static_cast<std::uint32_t>(TPP_LINK_EV_LOST));
  EXPECT_EQ(r.seen.back().arg, TPP_LINK_LOST_RETRIES);
}

TEST(Timer, WhenBothSidesAreReliableTheTimerIs2000msWithTwoRetries) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Ping();
  EXPECT_EQ(r.Tx(), "120101");
  r.At(3000 - 1);
  EXPECT_EQ(r.Tx(), "-");
  r.At(3000);
  EXPECT_EQ(r.Tx(), "120101");
  r.At(7000 - 1);
  EXPECT_EQ(r.Tx(), "-");
  r.At(7000);
  EXPECT_EQ(r.Tx(), "120101");
  r.At(15000 - 1);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  r.At(15000);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(r.seen.back().arg, TPP_LINK_LOST_RETRIES);
}

TEST(Timer, TheTimerIsRearmedOnlyWhenTheNextPacketIsTaken) {
  ResetApp();
  RigConfig c;
  c.flags = kLossy;
  Rig r(c);
  r.Open();
  (void)r.Ping();
  (void)r.Tx();
  r.At(1400);  // expired: not polled yet
  r.At(5000);  // still not polled: no second expiry, no loss
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  EXPECT_EQ(r.Tx(), "120101");
  r.At(5000 + 799);
  EXPECT_EQ(r.Tx(), "-");
  r.At(5800);
  EXPECT_EQ(r.Tx(), "120101");
}

TEST(Timer, AnAdvancingProgressAckRestartsTheTimerAndTheRetransmissionStartsAtTheAckedOffset) {
  ResetApp();
  RigConfig c;
  c.flags = kLossy;
  Rig r(c);
  r.Open();
  (void)r.Publish(1, 32, Twenty(), true);
  (void)r.Tx();
  const std::string second = r.Tx();
  EXPECT_EQ(second,
            "1310000E"
            "0E0F10111213");
  r.now = 1300;
  (void)r.Rx("2110000E");
  r.At(1400);
  EXPECT_EQ(r.Tx(), "-");  // the old timer was replaced
  r.At(1700 - 1);
  EXPECT_EQ(r.Tx(), "-");
  r.At(1700);
  EXPECT_EQ(r.Tx(), second);  // only what is beyond the acknowledged offset
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_COUNT(r, retransmits, 1U);
}

TEST(Timer, ARepeatedOrBackwardsProgressAckChangesNothing) {
  TPP_SKIP_WITHOUT_COUNTERS();
  ResetApp();
  RigConfig c;
  c.flags = kLossy;
  Rig r(c);
  r.Open();
  (void)r.Publish(1, 32, Twenty(), true);
  (void)r.Tx();
  (void)r.Tx();
  (void)r.Rx("2110000E");
  (void)r.Rx("2110000E");
  (void)r.Rx("21100005");
  EXPECT_COUNT(r, drop_bad_ack, 0U);
  EXPECT_COUNT(r, drop_unsolicited_ack, 0U);
}

TEST(Timer, AProgressAckBeyondWhatWasSentOrTheMessageIsBad) {
  TPP_SKIP_WITHOUT_COUNTERS();
  ResetApp();
  RigConfig c;
  c.flags = kLossy;
  Rig r(c);
  r.Open();
  (void)r.Publish(1, 32, Twenty(), true);
  (void)r.Tx();            // 14 bytes sent
  (void)r.Rx("21100010");  // offset 16: beyond sent_end
  EXPECT_COUNT(r, drop_bad_ack, 1U);
  (void)r.Tx();
  (void)r.Rx("21100014");  // offset 20 = the length
  EXPECT_COUNT(r, drop_bad_ack, 2U);
}

TEST(Timer, AProgressAckIsUnsolicitedWhenBothSidesAreReliableOrWhenTheMessageWasNotFragmented) {
  TPP_SKIP_WITHOUT_COUNTERS();
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Publish(1, 32, Twenty(), true);
  (void)r.Tx();
  (void)r.Tx();
  (void)r.Rx("2110000E");
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  RigConfig c;
  c.flags = kLossy;
  Rig q(c);
  q.Open();
  (void)q.Publish(1, 32, Bytes{0x01}, true);
  (void)q.Tx();
  (void)q.Rx("21100001");
  EXPECT_COUNT(q, drop_unsolicited_ack, 1U);
}

TEST(Timer, WhenBothSidesAreReliableARetransmissionRepeatsTheMessageFromOffsetZero) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Publish(1, 32, Twenty(), true);
  const std::string a = r.Tx();
  const std::string b = r.Tx();
  EXPECT_EQ(r.Tx(), "-");
  r.At(3000);
  EXPECT_EQ(r.Tx(), a);
  EXPECT_EQ(r.Tx(), b);
  EXPECT_EQ(r.Tx(), "-");
}

TEST(Timer, ALostFinalAckIsRepairedByTheRetransmission) {
  ResetApp();
  RigConfig c;
  c.flags = kLossy;
  Rig r(c);
  r.Open();
  (void)r.Publish(1, 32, Bytes{0x01}, true);
  EXPECT_EQ(r.Tx(), "1210002001");
  r.At(1400);
  EXPECT_EQ(r.Tx(), "1210002001");  // the same seq
  (void)r.Rx("201000");
  EXPECT_EQ(r.results.size(), 1U);
  r.At(60000);
  EXPECT_EQ(r.Tx(), "-");
}

TEST(Timer, TheSessionLossReportsTheMessageInFlight) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Publish(1, 32, Bytes{0x01}, true);
  (void)r.Tx();
  (void)r.Close(0);
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.results[0].status, static_cast<std::uint32_t>(TPP_LINK_STATUS_UNAVAILABLE));
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x01}, true), TPP_LINK_E_NOT_OPEN);
}
}  // namespace
}  // namespace tpp_test
