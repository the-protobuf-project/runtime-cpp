// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/selftest/runner_selftest.cc Self-tests of the runner against
 * the fake core: what a passing case does, and that each kind of difference fails.
 * @ingroup link_tests */
#include "gtest/gtest.h"
#include "link/tests/vectors/selftest/selftest_util.h"

namespace linkvec {
namespace {

std::uint32_t g_digest1 = 0;  // d(1) as the core saw it at "up"
std::uint8_t g_codec1 = 99;   // the second codec as the core saw it at "up"

// A fake core whose "up" queues the first HELLO unit AABB and goes to HELLO.
void ScriptUp() {
  fake::Reset();
  fake::Instance().on_call = [](const std::string& name, const Bytes&) {
    if (name == "up") {
      fake::Instance().tx.push_back({0xAA, 0xBB});
      fake::Instance().state = TPP_LINK_STATE_HELLO;
      const std::uint32_t* d =
          fake::Instance().cfg.names_prefix_digests;  // only valid while the link lives
      g_digest1 = d != nullptr ? d[1] : 0u;
      if (fake::Instance().cfg.codecs_len > 1) {
        g_codec1 = fake::Instance().cfg.codecs[1];
      }
    }
  };
}

TEST(RunnerSelf, PassingCaseDrivesTheApi) {
  ScriptUp();
  EXPECT_TRUE(Passed(
      "case ok\n  link mtu=23 names=1 digests=00000000,0000002A schema=BCA9AFE5 "
      "codecs=1,0 reliable=0\n"
      "  up 11223344\n  tx AABB\n  state HELLO\n  count CRC=0\n  deadline -\nend\n"));
  const fake::Core& c = fake::Instance();
  EXPECT_TRUE(c.memory_ok);
  EXPECT_FALSE(c.live);
  EXPECT_EQ(c.up_nonce, 0x11223344u);
  EXPECT_EQ(c.cfg.mtu, 23u);
  EXPECT_EQ(c.cfg.max_packet, 244u);
  EXPECT_EQ(c.cfg.names_count, 1u);
  EXPECT_EQ(c.cfg.names_digest, 0x2Au);
  EXPECT_EQ(g_digest1, 0x2Au);
  EXPECT_EQ(c.cfg.schema_digest, 0xBCA9AFE5u);
  EXPECT_EQ(c.cfg.codecs_len, 2u);
  EXPECT_EQ(g_codec1, 0u);
  EXPECT_EQ(c.cfg.transport_flags,
            TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED);
  EXPECT_EQ(c.cfg.reassembly_timeout_ms, 3000u);
  EXPECT_EQ(c.cfg.setup_timeout_ms, 10000u);
}

TEST(RunnerSelf, WrongTxFailsWithLineAndBytes) {
  ScriptUp();
  const std::string m = Failed("case wrong_tx\n  up 11223344\n  tx CCDD\nend\n");
  EXPECT_TRUE(Has(m, "demo.linkvec:4: case wrong_tx:"));
  EXPECT_TRUE(Has(m, "'tx CCDD'"));
  EXPECT_TRUE(Has(m, "expected CCDD, actual AABB"));
}

TEST(RunnerSelf, TxDashFailsWhenBytesComeBack) {
  ScriptUp();
  EXPECT_TRUE(Has(Failed("case t\n  up 11223344\n  tx -\nend\n"),
                  "(nothing expected) expected -, actual AABB"));
  fake::Reset();
  EXPECT_TRUE(Passed("case t\n  tx -\nend\n"));
  fake::Reset();
  EXPECT_TRUE(Has(Failed("case t\n  tx AA\nend\n"), "expected AA, actual -"));
}

TEST(RunnerSelf, UnconsumedCallbackFailsBeforeNextStep) {
  fake::Reset();
  fake::Instance().on_call = [](const std::string& name, const Bytes&) {
    if (name == "receive") {
      fake::EmitEvent(TPP_LINK_EV_OPEN, 3);
    }
  };
  const std::string m = Failed("case left_over\n  rx 00\n  tx -\nend\n");
  EXPECT_TRUE(Has(m, "demo.linkvec:4:"));
  EXPECT_TRUE(Has(m, "callbacks not consumed"));
  EXPECT_TRUE(Has(m, "event OPEN arg=3"));
  EXPECT_TRUE(Passed("case consumed\n  rx 00\n  got event OPEN arg=3\n  tx -\nend\n"));
}

TEST(RunnerSelf, UnconsumedCallbackFailsAtEnd) {
  fake::Reset();
  fake::Instance().on_call = [](const std::string& name, const Bytes&) {
    if (name == "receive") {
      fake::EmitEvent(TPP_LINK_EV_CAN_SEND, 0);
    }
  };
  const std::string m = Failed("case left_over\n  rx 00\nend\n");
  EXPECT_TRUE(Has(
      m, "demo.linkvec:4: case left_over: callbacks not consumed by a 'got' before end"));
  EXPECT_TRUE(Has(m, "event CAN_SEND"));
}

TEST(RunnerSelf, WrongCounterFails) {
  fake::Reset();
  fake::Instance().counters.drop_crc = 1;
  fake::Instance().counters.refused_busy = 4;
  const std::string m = Failed("case c\n  count CRC=2\nend\n");
  EXPECT_TRUE(Has(m, "count CRC: expected 2, actual 1"));
  EXPECT_TRUE(Has(m, "CRC=1 REFUSED_BUSY=4"));
  EXPECT_TRUE(
      Passed("case c\n  count CRC=1 REFUSED_BUSY=4 BAD_FORMAT=0 PACKETS_IN=0\nend\n"));
  EXPECT_TRUE(Has(Failed("case c\n  count REFUSED_BUSY=3\nend\n"),
                  "REFUSED_BUSY: expected 3, actual 4"));
}

TEST(RunnerSelf, StateAndDeadlineMismatchFail) {
  fake::Reset();
  fake::Instance().deadline = 500;
  EXPECT_TRUE(
      Has(Failed("case s\n  state OPEN\nend\n"), "state: expected OPEN, actual CLOSED"));
  EXPECT_TRUE(Passed("case d\n  deadline 500\n  state CLOSED\nend\n"));
  EXPECT_TRUE(
      Has(Failed("case d\n  deadline -\nend\n"), "deadline: expected -, actual 500"));
  EXPECT_TRUE(Has(Failed("case d\n  deadline 501\nend\n"), "expected 501, actual 500"));
}

}  // namespace
}  // namespace linkvec
