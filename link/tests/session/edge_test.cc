// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/edge_test.cc The HELLO rules of spec.md section 8.2 in states
 * CLOSED and HELLO: own nonce, incompatible versions, the stray rule, down and close.
 * @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/session/rig.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Hello;
using tpp_test::Rig;

constexpr std::uint32_t kMine = 0x11223344U;
constexpr std::uint32_t kPeer = 0xA1B2C3D4U;
const Bytes kStray = {0x12, 0x10, 0x00, 0x20,
                      0x01};  // a DATA packet that parses (channel 1, id 32, ACKREQ)

TEST(HelloOwnNonce, DroppedNonceReplacedNothingSent) {
  Rig r;
  r.nonces = {0x5566AA01U};
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(r.Rx(Hello(kMine, 0)), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_bad_hello, 1U);
  EXPECT_TRUE(r.Take().empty());
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U);
  r.now = 1500;
  EXPECT_EQ(r.Take(), Hello(0x5566AA01U, 0));
}

TEST(HelloOwnNonce, EchoingMeStillDoesNotEstablish) {
  Rig r;
  r.nonces = {0x5566AA01U};
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(r.Rx(Hello(kMine, kMine)), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_TRUE(r.Take().empty());
}

TEST(HelloOwnNonce, ABadNonceSourceFallsBackToACounter) {
  Rig r;  // the queue is empty: the source answers 0
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(r.Rx(Hello(kMine, 0)), TPP_LINK_OK);
  r.now += 500;
  const Bytes h = r.Take();
  ASSERT_EQ(h.size(), 18U);
  const Bytes old = Hello(kMine, 0);
  EXPECT_NE(Bytes(h.begin() + 2, h.begin() + 6), Bytes(old.begin() + 2, old.begin() + 6))
      << "a new nonce, not the old one";
}

TEST(HelloIncompatible, OneEventAndOneReplyPerNonceNeverEstablished) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  r.now += 100;
  EXPECT_EQ(r.Rx(Hello(kPeer, 0, false, 0x22)), TPP_LINK_OK);
  EXPECT_EQ(r.Events(TPP_LINK_EV_INCOMPATIBLE), 1U);
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_EQ(r.Rx(Hello(kPeer, 0, false, 0x22)), TPP_LINK_OK);
  EXPECT_TRUE(r.Take().empty());
  EXPECT_EQ(r.Events(TPP_LINK_EV_INCOMPATIBLE), 1U);
  EXPECT_EQ(r.Rx(Hello(kPeer, kMine, true, 0x22)), TPP_LINK_OK)
      << "even an echo does not establish";
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(r.Rx(Hello(0x0B0B0B0BU, 0, false, 0x22)), TPP_LINK_OK);
  EXPECT_EQ(r.Events(TPP_LINK_EV_INCOMPATIBLE), 2U);
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U) << "the schedule is not changed";
}

TEST(HelloStray, DataAndAckInHelloAnswerWithAHelloOncePer100Ms) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(r.Rx(kStray), TPP_LINK_OK);
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_COUNT(r, drop_not_established, 1U);
  r.now += 99;
  EXPECT_EQ(r.Rx(kStray), TPP_LINK_OK);
  EXPECT_TRUE(r.Take().empty());
  r.now += 1;
  EXPECT_EQ(r.Rx(Bytes{0x20, 0x10, 0x00}), TPP_LINK_OK);  // an ACK
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_COUNT(r, drop_not_established, 3U);
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U);
}

TEST(HelloStray, AParseFailureNeverCausesOne) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(r.Rx(Bytes{0x10, 0x10}), TPP_LINK_OK);
  EXPECT_EQ(r.Rx(Bytes{0x14, 0x10, 0x00, 0x20, 0x01}), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_truncated, 1U);
  EXPECT_COUNT(r, drop_reserved_flag, 1U);
  EXPECT_TRUE(r.Take().empty());
}

TEST(HelloClosed, EverythingIsDroppedSilently) {
  Rig r;
  EXPECT_EQ(r.Rx(Hello(kPeer, 0)), TPP_LINK_OK);
  EXPECT_EQ(r.Rx(kStray), TPP_LINK_OK);
  EXPECT_COUNT(r, drop_not_established, 2U);
  EXPECT_TRUE(r.Take().empty());
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_EQ(tpp_link_next_deadline(r.l()),
            static_cast<std::uint64_t>(TPP_LINK_NO_DEADLINE));
}

TEST(HelloDown, TransportDownInHelloIsSilent) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_TRUE(r.seen.empty());
  EXPECT_COUNT(r, sessions_lost, 0U);
  r.Up(0x77U);
  EXPECT_EQ(r.Take(), Hello(0x77U, 0));
}

TEST(HelloDown, LocalCloseInHelloIsClosedAtOnce) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(tpp_link_close(r.l(), 0, r.now), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_TRUE(r.Take().empty());
  EXPECT_TRUE(r.seen.empty());
}

}  // namespace
