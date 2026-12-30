// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/channel/timer_retransmit_test.cc The retransmission of the channel
 * layer (spec.md sections 6.3, 6.4): a progress ACK beyond what was sent or unsolicited,
 * a retransmission from offset 0 when both sides are reliable, a lost final ACK repaired,
 * and the session loss that reports the message in flight. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/channel/fake_messages.h"
#include "link/tests/channel/timer_rig.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {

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

TEST(Timer,
     AProgressAckIsUnsolicitedWhenBothSidesAreReliableOrWhenTheMessageWasNotFragmented) {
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
