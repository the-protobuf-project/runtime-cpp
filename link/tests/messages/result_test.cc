// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/messages/result_test.cc The result of an acknowledged publish
 * (spec.md sections 6.7, 7.5 and 8.7): the mapping of every final ACK status, BUSY, the
 * order of the completion and CAN_SEND, a publish from inside on_result, and the loss of
 * the session. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/messages/rig.h"

namespace tpp_test {
namespace {

// A final ACK for channel 1: status s (0..15) and seq.
std::string Ack(std::uint32_t status, std::uint32_t seq) {
  static const char* d = "0123456789ABCDEF";
  std::string s = "201";
  s += d[status & 15U];
  s += d[(seq >> 4) & 15U];
  s += d[seq & 15U];
  return s;
}

TEST(Result, EveryFinalStatusMapsAsInSection75) {
  // final ACK status -> call status (spec.md 7.5); BUSY is tested apart: it resends
  // first.
  const std::uint32_t expect[16] = {0,  0,  3,  12, 12, 9,  12, 3,
                                    13, 13, 13, 13, 13, 13, 13, 13};
  MsgRig r;
  r.Open();
  std::uint32_t seq = 0;
  for (std::uint32_t s = 0; s < 16; ++s) {
    if (s == 1) {
      continue;
    }
    ASSERT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_OK) << "status " << s;
    (void)r.Tx();
    r.log.clear();
    EXPECT_EQ(r.Rx(Ack(s, seq++)), TPP_LINK_OK);
    ASSERT_GE(r.log.size(), 1U) << "status " << s;
    EXPECT_EQ(r.log[0], "result " + std::to_string(expect[s]) + " call 0")
        << "final ACK status " << s;
  }
}

TEST(Result, BusyAfterEightResendsIsResourceExhausted) {
  MsgRig r;
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_OK);
  for (std::uint32_t send = 0; send < 9; ++send) {
    EXPECT_NE(r.Tx(), "-") << "send " << send;
    EXPECT_EQ(r.Logged("result"), 0U);
    (void)r.Rx(Ack(1, send));
    r.At(r.now + 4000);  // longer than every BUSY delay
  }
  ASSERT_EQ(r.Logged("result"), 1U);
  EXPECT_EQ(r.log[0], "result 8 call 0");
  EXPECT_EQ(r.Tx(), "-") << "no tenth send";
}

TEST(Result, TheCompletionIsReportedBeforeCanSend) {
  MsgRig r;
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_OK);
  EXPECT_EQ(r.Publish(1, 32, Bytes{2}, true), TPP_LINK_E_WOULD_BLOCK);
  EXPECT_EQ(r.Publish(2, 32, Bytes{2}, true), TPP_LINK_OK)
      << "another channel has its own position and a free slot";
  (void)r.Tx();
  (void)r.Tx();
  (void)r.Rx(Ack(0, 0));
  EXPECT_EQ(r.log, (std::vector<std::string>{"result 0 call 0", "event 3 0"}));
}

TEST(Result, AnOnResultMayPublishAgain) {
  MsgRig r;
  r.Open();
  std::int32_t again = TPP_LINK_E_NOT_FOUND;
  r.in_result = [&again](MsgRig& g) { again = g.Publish(1, 33, Bytes{9}, true); };
  ASSERT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_OK);
  (void)r.Tx();
  (void)r.Rx(Ack(0, 0));
  EXPECT_EQ(again, TPP_LINK_OK)
      << "the slot and the position are free when the completion is reported";
  EXPECT_EQ(r.Tx(), "1210012109");
}

TEST(Result, ASessionLossFailsAnAcknowledgedPublishThenRaisesLostAndClearsTheFlag) {
  MsgRig r;
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_OK);
  EXPECT_EQ(r.Publish(1, 32, Bytes{2}, true),
            TPP_LINK_E_WOULD_BLOCK);  // the CAN_SEND flag is set
  (void)r.Tx();
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(r.log, (std::vector<std::string>{"result 14 call 0", "event 2 4"}))
      << "UNAVAILABLE first, then LOST; no CAN_SEND";
}

TEST(Result, ALocalCloseFailsItWithNoLostEvent) {
  MsgRig r;
  r.Open();
  ASSERT_EQ(r.Publish(1, 32, Bytes{1}, true), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_close(r.l(), 0, r.now), TPP_LINK_OK);
  EXPECT_EQ(r.log, std::vector<std::string>{"result 14 call 0"});
}

}  // namespace
}  // namespace tpp_test
