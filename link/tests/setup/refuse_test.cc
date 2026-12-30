// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/setup/refuse_test.cc The refusals of a SETUP (spec.md
 * sections 8.5, 8.6): the TLV scan failures, a second SETUP, a SETUP that is too large,
 * the refusal of mine, and setup_timeout. @ingroup link_tests */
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

TEST(Setup, ACriticalTlvIsAnsweredUnsupportedAndTheSessionStaysEstablishedForGood) {
  Rig r(RigConfig{});
  r.Establish();
  (void)r.Tx();
  (void)r.Rx(PeerSetup(std::string(kNamesOk) + kSchemaOk + kCodecsOk + "8600"));
  EXPECT_EQ(r.Tx(), "200400");
  EXPECT_COUNT(r, refused_unsupported, 1U);
  ASSERT_TRUE(!(r.seen.empty()));
  EXPECT_EQ(r.seen.back().code, static_cast<std::uint32_t>(TPP_LINK_EV_NOT_OPEN));
  EXPECT_EQ(r.seen.back().arg, 4);
  (void)r.Rx("200000");
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  r.At(1000 + 10000 + 5000);  // the refusal stopped setup_timeout
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  EXPECT_EQ(r.Events(TPP_LINK_EV_LOST), 0U);
}

TEST(Setup, EveryMalformedSetupIsRefusedAndTheFirstFailureDecides) {
  const char* const bad[] = {
      "01060300"
      "7FBEBB14"
      "0204E5AFA9BC",  // CODECS missing
      "0105"
      "0300"
      "7FBEBB"
      "0204E5AFA9BC030101",  // NAMES with length 5
      "0204E5AFA9BC"
      "0106"
      "0300"
      "7FBEBB14"
      "030101",  // out of order
      "01060300"
      "7FBEBB14"
      "01060300"
      "7FBEBB14"
      "0204E5AFA9BC030101",  // repeated
      "01060300"
      "7FBEBB14"
      "0204E5AFA9BC"
      "0300",  // CODECS empty
      "01060300"
      "7FBEBB14"
      "0204E5AFA9BC"
      "030901020304050607 0809",  // CODECS 9 long
      "01060300"
      "7FBEBB14"
      "0204E5AFA9BC"
      "0301",  // length runs past the end
      "01060300"
      "7FBEBB14"
      "0204E5AFA9BC030101"
      "05",  // one byte left over
      "",    // nothing
  };
  for (const char* b : bad) {
    std::string t = b;
    t.erase(std::remove(t.begin(), t.end(), ' '), t.end());
    Rig r;
    r.Establish();
    (void)r.Tx();
    (void)r.Rx(PeerSetup(t));
    EXPECT_EQ(r.Tx(), "200700");
    EXPECT_EQ(r.seen.back().code, static_cast<std::uint32_t>(TPP_LINK_EV_NOT_OPEN));
    EXPECT_EQ(r.seen.back().arg, 7);
  }
  Rig q;  // the critical TLV comes first: UNSUPPORTED, although a type is missing too
  q.Establish();
  (void)q.Tx();
  (void)q.Rx(
      PeerSetup("8600"
                "0106"
                "0300"
                "7FBEBB14"));
  EXPECT_EQ(q.Tx(), "200400");
}

TEST(Setup, ASecondSetupIsUnsupportedAndRaisesNothing) {
  Rig r;
  r.Open();
  const std::size_t n = r.seen.size();
  (void)r.Rx("120001010603007FBEBB140204E5AFA9BC030101");
  EXPECT_EQ(r.Tx(), "200401");
  EXPECT_EQ(r.seen.size(), n);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
}

// A SETUP that was refused counts as the peer's SETUP of the session (spec.md
// section 8.5): the next one is UNSUPPORTED and is not processed, so no OPEN, no second
// event and no timeout, even though it is valid.
TEST(Setup, ASetupAfterARefusedOneIsUnsupportedAndNotProcessed) {
  const std::string refused[] = {PeerSetup("8600"
                                           "0106"
                                           "0300"
                                           "7FBEBB14"),
                                 PeerSetup("0106"),
                                 "1300000041"
                                 "00"};
  const char* const answer[] = {"200400", "200700",
                                "200200"};  // UNSUPPORTED, MALFORMED, TOO_LARGE
  for (int i = 0; i < 3; ++i) {
    Rig r;
    r.Establish();
    (void)r.Tx();
    (void)r.Rx(refused[i]);
    EXPECT_EQ(r.Tx(), answer[i]) << "refusal " << i;
    (void)r.Rx(
        "200000");  // my SETUP is acknowledged: only the peer's is missing for OPEN
    const std::size_t n = r.seen.size();
    (void)r.Rx("120001010603007FBEBB140204E5AFA9BC030101");
    EXPECT_EQ(r.Tx(), "200401") << "refusal " << i;
    EXPECT_EQ(r.seen.size(), n) << "nothing is reported for the second SETUP";
    EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
    r.At(1000 + 30000);
    EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED))
        << "no setup_timeout";
  }
}

// The refusal of MY SETUP by the peer is no SETUP of the peer: its first SETUP is
// processed.
TEST(Setup, TheFirstSetupOfThePeerAfterTheRefusalOfMineIsProcessed) {
  Rig r;
  r.Establish();
  (void)r.Tx();
  (void)r.Rx("200400");
  (void)r.Rx("120000010603007FBEBB140204E5AFA9BC030101");
  EXPECT_EQ(r.Tx(), "200000");
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED))
      << "mine was refused: never OPEN";
}

TEST(Setup, ASetupOverSixtyFourBytesIsTooLarge) {
  Rig r;
  r.Establish();
  (void)r.Tx();
  (void)r.Rx(
      "1300000041"
      "00");  // total_len 65, one byte
  EXPECT_EQ(r.Tx(), "200200");
  EXPECT_EQ(r.seen.back().code, static_cast<std::uint32_t>(TPP_LINK_EV_NOT_OPEN));
  EXPECT_EQ(r.seen.back().arg, 2);
}

TEST(Setup, ARefusalOfMySetupIsReportedAndStopsTheTimeout) {
  for (std::uint32_t status : {2U, 4U, 7U}) {
    Rig r;
    r.Establish();
    (void)r.Tx();
    char ack[16];
    std::snprintf(ack, sizeof(ack), "200%X00", status);
    (void)r.Rx(ack);
    ASSERT_TRUE(!(r.seen.empty()));
    EXPECT_EQ(r.seen.back().code, static_cast<std::uint32_t>(TPP_LINK_EV_NOT_OPEN));
    EXPECT_EQ(r.seen.back().arg, static_cast<std::int32_t>(status));
    r.At(1000 + 20000);
    EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  }
}

TEST(Setup, WithoutARefusalSetupTimeoutLosesTheSessionAndStartsAgain) {
  RigConfig c;
  c.setup_timeout_ms = 3000;
  Rig r(c);
  r.Establish();
  r.At(1000 + 2999);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  r.At(1000 + 3000);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(r.seen.back().code, static_cast<std::uint32_t>(TPP_LINK_EV_LOST));
  EXPECT_EQ(r.seen.back().arg, TPP_LINK_LOST_SETUP_TIMEOUT);
}
}  // namespace
}  // namespace tpp_test
