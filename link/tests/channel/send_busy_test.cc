// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/channel/send_busy_test.cc The final ACK rows of the send side
 * (spec.md sections 6.6, 6.7): BUSY sends the message again as a new one up to nine sends
 * and holds the channel and its slot, every other final status ends the message, and an
 * ACK that matches nothing is unsolicited. @ingroup link_tests */
#include <cstdint>
#include <cstdio>

#include "gtest/gtest.h"
#include "link/tests/channel/fake_messages.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {

TEST(Send, BusyIsSentAgainAsANewMessageUpToNineSends) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Publish(1, 32, Bytes{0x01}, true);
  std::uint64_t t = 1000;
  const std::uint32_t delays[8] = {100, 200, 400, 800, 1600, 3200, 3200, 3200};
  for (std::uint32_t send = 0; send < 8; ++send) {
    char want[16];
    std::snprintf(want, sizeof(want), "12100%X2001", send);
    EXPECT_EQ(r.Tx(), want);
    char busy[16];
    std::snprintf(busy, sizeof(busy), "20110%X", send);
    r.now = t;
    (void)r.Rx(busy);
    EXPECT_TRUE(r.results.empty());
    r.At(t + delays[send] - 1);
    EXPECT_EQ(r.Tx(), "-");
    t += delays[send];
    r.At(t);
  }
  EXPECT_EQ(r.Tx(), "1210082001");
  (void)r.Rx("201108");
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.results[0].status,
            static_cast<std::uint32_t>(TPP_LINK_STATUS_RESOURCE_EXHAUSTED));
  ASSERT_EQ(App().ended.size(), 1U);
  EXPECT_EQ(App().ended[0].ack_status, 1U);
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x01}, true), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "1210092001");
}

TEST(Send, ABusyMessageHoldsTheChannelAndItsSlot) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Publish(1, 32, Bytes{0x01}, true);
  (void)r.Tx();
  (void)r.Rx("201100");
  EXPECT_EQ(r.Publish(1, 32, Bytes{0x02}, true),
            TPP_LINK_E_WOULD_BLOCK);  // a message in BusyWait counts as in flight
}

TEST(Send, EveryOtherFinalStatusEndsTheMessage) {
  ResetApp();
  Rig r;
  r.Open();
  for (std::uint32_t status = 2; status <= 7; ++status) {
    ASSERT_EQ(r.Publish(1, 32, Bytes{0x01}, true), TPP_LINK_OK);
    (void)r.Tx();
    char ack[16];
    std::snprintf(ack, sizeof(ack), "201%X%02X", status, status - 2);
    (void)r.Rx(ack);
    ASSERT_EQ(App().ended.size(), status - 1);
    EXPECT_EQ(App().ended.back().ack_status, status);
  }
}

TEST(Send, AnAckThatMatchesNothingIsUnsolicited) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx("201000");  // nothing in flight
  EXPECT_COUNT(r, drop_unsolicited_ack, 1U);
  (void)r.Publish(1, 32, Bytes{0x01}, true);
  (void)r.Tx();
  (void)r.Rx("201005");  // another seq
  EXPECT_COUNT(r, drop_unsolicited_ack, 2U);
  (void)r.Rx("209000");  // a channel this side does not have
  EXPECT_COUNT(r, drop_no_channel, 1U);
  (void)r.Rx("201000");
  EXPECT_EQ(r.results.size(), 1U);
  (void)r.Rx("201000");  // the same final ACK again
  EXPECT_COUNT(r, drop_unsolicited_ack, 3U);
}
}  // namespace
}  // namespace tpp_test
