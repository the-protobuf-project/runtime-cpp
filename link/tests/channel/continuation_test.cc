// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/channel/continuation_test.cc A continuation fragment (offset > 0) is
 * not admitted again (spec.md sections 3.2 rule 5 and 5.4): its kind nibble is not looked
 * at, it is matched to its slot, and with no slot it is answered BUSY (acknowledged) or
 * dropped (NO_SLOT) whatever the nibble says. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/channel/fake_messages.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {
TEST(Continuation, ABestEffortContinuationIgnoresItsKindNibble) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx(
      "1110000005"
      "20AABB");               // PUBLISH, id 32
  (void)r.Rx("11110002CCDD");  // the nibble says REQUEST, which needs ACKREQ: no PROTOCOL
  (void)r.Rx("111F0004EE");    // a reserved nibble: no UNSUPPORTED
  EXPECT_COUNT(r, drop_protocol, 0U);
  EXPECT_COUNT(r, refused_unsupported, 0U);
  ASSERT_EQ(App().delivered.size(), 1U);
  EXPECT_EQ(App().delivered[0].kind, 0U);  // PUBLISH
  EXPECT_EQ(App().delivered[0].payload, (Bytes{0xAA, 0xBB, 0xCC, 0xDD, 0xEE}));
}

TEST(Continuation, AnAcknowledgedContinuationIgnoresItsKindNibble) {
  ResetApp();
  Rig r;
  r.Open();
  (void)r.Rx(
      "1310000005"
      "20AABB");
  (void)r.Rx("13160002CCDD");  // kind 6 is reserved
  (void)r.Rx("13130004EE");    // and 3 (CANCEL) is not the message's kind
  EXPECT_COUNT(r, refused_unsupported, 0U);
  ASSERT_EQ(App().delivered.size(), 1U);
  EXPECT_EQ(r.Tx(), "201000");
}

TEST(Continuation, ABestEffortFragmentOnChannelZeroIsStillRefusedWhatItsNibbleSays) {
  ResetApp();
  Rig r;
  r.Establish();
  (void)r.Rx(
      "1101000202"
      "AABB");  // a continuation (offset 2) of channel 0, no ACKREQ
  EXPECT_COUNT(r, drop_protocol, 1U);
  EXPECT_COUNT(r, drop_no_slot, 0U);
}

TEST(Continuation, AContinuationWithNoSlotIsBusyInEveryStateAndNeverRefusesASetup) {
  ResetApp();
  Rig r;
  r.Establish();  // ESTABLISHED: the peer's SETUP is not processed, setup_timeout runs
  const std::uint64_t deadline = tpp_link_next_deadline(r.l());
  (void)r.Rx(
      "13300002CCDD");  // channel 3 is not receive-ready, and still no NOT_OPEN: BUSY
  EXPECT_EQ(r.Tx(), "203100");
  (void)r.Rx("13000002CCDD");  // channel 0, the nibble says SETUP: BUSY, and that is no
                               // refusal of a SETUP
  EXPECT_EQ(r.Tx(), "200100");
  EXPECT_COUNT(r, refused_busy, 2U);
  EXPECT_COUNT(r, refused_not_open, 0U);
  EXPECT_EQ(tpp_link_next_deadline(r.l()), deadline) << "setup_timeout still runs";
}
}  // namespace
}  // namespace tpp_test
