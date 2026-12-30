// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/setup/ping_test.cc PING and CLOSE on channel 0 (spec.md
 * sections 5.5, 8.5, 8.7): my PING and its results, the answer to the peer's PING, CLOSE
 * both ways. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {
TEST(Ping, MyPingIsAnAcknowledgedMessageOnChannelZero) {
  Rig r;
  r.Open();
  EXPECT_EQ(r.Ping(), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "120101");
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(r.Rx("200001"), TPP_LINK_OK);
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.results[0].call_id, 0U);
  EXPECT_EQ(r.results[0].status, 0U);
}

TEST(Ping, TheFinalStatusIsMappedByTheTableOfSection7_5) {
  const struct {
    const char* ack;
    std::uint32_t want;
  } rows[] = {{"200201", 3}, {"200301", 12}, {"200401", 12},
              {"200501", 9}, {"200601", 12}, {"200701", 3}};
  for (const auto& row : rows) {
    Rig r;
    r.Open();
    (void)r.Ping();
    (void)r.Tx();
    (void)r.Rx(row.ack);
    ASSERT_EQ(r.results.size(), 1U);
    EXPECT_EQ(r.results[0].status, row.want);
  }
}

TEST(Ping, ABusyPingIsSentAgainAsANewMessage) {
  Rig r;
  r.Open();
  (void)r.Ping();
  (void)r.Tx();
  (void)r.Rx("200101");
  r.At(1099);
  EXPECT_EQ(r.Tx(), "-");
  r.At(1100);
  EXPECT_EQ(r.Tx(), "120102");
  (void)r.Rx("200002");
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.results[0].status, 0U);
}

TEST(Ping, ASecondPingWaitsUntilTheFirstEndsThenCanSendIsReported) {
  Rig r;
  r.Open();
  EXPECT_EQ(r.Ping(), TPP_LINK_OK);
  EXPECT_EQ(r.Ping(), TPP_LINK_E_WOULD_BLOCK);
  (void)r.Tx();
  (void)r.Rx("200001");
  EXPECT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.Events(TPP_LINK_EV_CAN_SEND), 1U);
  EXPECT_EQ(r.Ping(), TPP_LINK_OK);
}

TEST(Ping, APingIsRefusedBeforeEstablishedAndAllowedInEstablished) {
  Rig r;
  EXPECT_EQ(r.Ping(), TPP_LINK_E_NOT_OPEN);
  r.Establish();
  (void)r.Tx();  // my SETUP is in flight: the one acknowledged message of channel 0
  EXPECT_EQ(r.Ping(), TPP_LINK_E_WOULD_BLOCK);
  (void)r.Rx("200000");
  EXPECT_EQ(r.Ping(), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "120101");
}

TEST(Ping, PingsOfZeroToEightBytesAreAnsweredOkAndNineAreMalformed) {
  Rig r;
  r.Open();
  (void)r.Rx("120101");
  EXPECT_EQ(r.Tx(), "200001");
  (void)r.Rx("1201020001020304050607");
  EXPECT_EQ(r.Tx(), "200002");
  (void)r.Rx("120103000102030405060708");
  EXPECT_EQ(r.Tx(), "200703");
  EXPECT_COUNT(r, refused_malformed, 1U);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
}

// Spec.md section 5.4 step 5: a first fragment needs a payload byte, on channel 0 (no
// message header) as on the others.
TEST(Ping,
     AFirstFragmentOnChannel0WithNoPayloadByteIsMalformedAndItsCopyRepeatsTheAnswer) {
  Rig r;
  r.Open();
  (void)r.Rx("130101000A");  // PING, seq 1, FRAG and ACKREQ, offset 0, total_len 10, no
                             // payload byte
  EXPECT_EQ(r.Tx(), "200701") << "final ACK MALFORMED, the seq is consumed";
  EXPECT_COUNT(r, refused_malformed, 1U);
  (void)r.Rx("130101000A");  // a copy of it
  EXPECT_EQ(r.Tx(), "200701") << "the final ACK again, no progress ACK with offset 0";
  EXPECT_EQ(r.Tx(), "-");
  (void)r.Rx("120102");  // the next PING is taken as usual: no reassembly slot was held
  EXPECT_EQ(r.Tx(), "200002");
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
}

TEST(Ping, TheLossOfTheSessionEndsAPingInFlightWithUnavailable) {
  Rig r;
  r.Open();
  (void)r.Ping();
  (void)r.Tx();
  (void)r.Rx("10020000");  // CLOSE, reason 0
  ASSERT_EQ(r.results.size(), 1U);
  EXPECT_EQ(r.results[0].status, static_cast<std::uint32_t>(TPP_LINK_STATUS_UNAVAILABLE));
  EXPECT_EQ(r.seen.back().code, static_cast<std::uint32_t>(TPP_LINK_EV_LOST));
  EXPECT_EQ(r.seen.back().arg, TPP_LINK_LOST_CLOSE);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
}

TEST(Ping, ACloseIsHonouredInEstablishedToo) {
  Rig r;
  r.Establish();
  (void)r.Rx("10020000");
  EXPECT_EQ(r.seen.back().arg, TPP_LINK_LOST_CLOSE);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
}

TEST(Ping, MyCloseIsBestEffortAndIsTheOnlyThingSentAfterIt) {
  Rig r;
  r.Open();
  EXPECT_EQ(r.Close(0), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "10020000");
  EXPECT_EQ(r.Tx(), "-");
  EXPECT_EQ(r.Events(TPP_LINK_EV_LOST), 0U);  // a local close raises no SESSION_LOST
}
}  // namespace
}  // namespace tpp_test
