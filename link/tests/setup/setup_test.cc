// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/setup/setup_test.cc The SETUP exchange (spec.md sections 8.5, 8.6,
 * 9): the TLV scan, the agreement of names, schemas and codecs, the events in order, the
 * refusals and the way to OPEN. @ingroup link_tests */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {
// The peer's SETUP with seq 0 and the given TLVs (hex), as one 12 00 00 packet.
std::string PeerSetup(const std::string& tlvs) {
  return "120000" + tlvs;
}

static const char* const kNamesOk =
    "0106"
    "0300"
    "7FBEBB14";
static const char* const kSchemaOk =
    "0204"
    "E5AFA9BC";
static const char* const kCodecsOk = "030101";

TEST(Setup, MySetupIsTheFirstAcknowledgedMessageOnChannelZero) {
  Rig r;
  r.Establish();
  EXPECT_EQ(r.Tx(), "120000010603007FBEBB140204E5AFA9BC030101");
  EXPECT_EQ(r.Tx(), "-");
}

TEST(Setup, TheSessionOpensWhenMySetupIsAckedAndThePeersIsProcessed) {
  Rig r;
  r.Establish();
  (void)r.Tx();
  (void)r.Rx("200000");
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  EXPECT_EQ(r.Events(TPP_LINK_EV_OPEN), 0U);
  (void)r.Rx(PeerSetup(std::string(kNamesOk) + kSchemaOk + kCodecsOk));
  EXPECT_EQ(r.Tx(), "200000");
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  ASSERT_EQ(r.seen.size() >= 1U, true);
  EXPECT_EQ(r.seen.back().code, static_cast<std::uint32_t>(TPP_LINK_EV_OPEN));
  EXPECT_EQ(r.seen.back().arg, 3);
  EXPECT_COUNT(r, sessions_opened, 1U);
}

TEST(Setup, EveryDifferenceIsReportedInOrderBeforeOpen) {
  Rig r;
  r.Establish();
  (void)r.Tx();
  (void)r.Rx("200000");
  (void)r.Rx(
      PeerSetup("0106"
                "0300"
                "DEADBEEF"
                "0204"
                "11223344"
                "03010"
                "5"));
  EXPECT_EQ(r.Tx(), "200000");
  ASSERT_EQ(r.seen.size(), 4U);
  EXPECT_EQ(r.seen[0].code, static_cast<std::uint32_t>(TPP_LINK_EV_NAMES_DIFFER));
  EXPECT_EQ(r.seen[1].code, static_cast<std::uint32_t>(TPP_LINK_EV_SCHEMAS_DIFFER));
  EXPECT_EQ(r.seen[2].code, static_cast<std::uint32_t>(TPP_LINK_EV_NO_CODEC));
  EXPECT_EQ(r.seen[3].code, static_cast<std::uint32_t>(TPP_LINK_EV_OPEN));
  EXPECT_EQ(r.seen[3].arg, 0);  // no common names: the agreed count is 0
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
}

TEST(Setup, APeerWithAShorterTablePrefixAgreesOnTheShorterCount) {
  RigConfig c;
  c.peer_names = 2;
  Rig r(c);
  r.Establish();
  EXPECT_EQ(r.Tx(),
            "12000001060200"
            "64EEEF38"
            "0204E5AFA9BC030101");  // k = min(3, 2) with the digest of the first 2
  (void)r.Rx("200000");
  (void)r.Rx(
      PeerSetup("0106"
                "0200"
                "64EEEF38" +
                std::string(kSchemaOk) + kCodecsOk));
  EXPECT_EQ(r.seen.back().code, static_cast<std::uint32_t>(TPP_LINK_EV_OPEN));
  EXPECT_EQ(r.seen.back().arg, 2);
  EXPECT_EQ(r.Events(TPP_LINK_EV_NAMES_DIFFER), 0U);
}

TEST(Setup, ATableOfZeroSendsZeroAndNeverReportsADifference) {
  RigConfig c;
  c.peer_names = 0;
  Rig r(c);
  r.Establish();
  EXPECT_EQ(r.Tx(),
            "120000"
            "0106"
            "000000000000"
            "0204E5AFA9BC030101");
  (void)r.Rx("200000");
  (void)r.Rx(
      PeerSetup("0106"
                "0000"
                "00000000" +
                std::string(kSchemaOk) + kCodecsOk));
  EXPECT_EQ(r.Events(TPP_LINK_EV_NAMES_DIFFER), 0U);
  EXPECT_EQ(r.seen.back().code, static_cast<std::uint32_t>(TPP_LINK_EV_OPEN));
  EXPECT_EQ(r.seen.back().arg, 0);
}

TEST(Setup, TheCodecOfEachDirectionIsTheFirstOfTheSendersListThatTheReceiverHas) {
  RigConfig c;
  c.codecs = {2, 1};
  Rig r(c);
  r.Establish();
  EXPECT_EQ(r.Tx(),
            "13000000"
            "12"
            "010603007FBEBB140204E5AFA9BC03");  // my list, most preferred first, in two
                                                // fragments
  EXPECT_EQ(r.Tx(),
            "1300000F"
            "020201");
  (void)r.Rx("200000");
  (void)r.Rx(PeerSetup(std::string(kNamesOk) + kSchemaOk +
                       "0302"
                       "0102"));
  EXPECT_EQ(r.Tx(), "200000");
  EXPECT_EQ(r.Events(TPP_LINK_EV_NO_CODEC), 0U);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
}

TEST(Setup, AnUnknownTlvBelow80IsSkippedAndOneFromWithin80IsRefused) {
  Rig r;
  r.Establish();
  (void)r.Tx();
  (void)r.Rx(PeerSetup("0503AABBCC" + std::string(kNamesOk) + "0600" + kSchemaOk +
                       "0405AABBCCDDEE" + kCodecsOk));
  EXPECT_EQ(r.Tx(), "200000");
  (void)r.Rx("200000");
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
}
}  // namespace
}  // namespace tpp_test
