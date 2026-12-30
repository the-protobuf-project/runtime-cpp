// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/nonce_test.cc The nonce of a new attempt (spec.md
 * section 8.1): the nonce source is asked once; a value that is 0, the previous own nonce
 * or the peer nonce last seen is replaced by the previous own nonce plus 1, plus 1 again
 * while it is still one of the three; a NULL source counts as one that gives 0.
 * transport_up with the nonce 0 returns INVALID_ARGUMENT after the due timers ran (api.md
 * section 2). @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/session/rig.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Hello;
using tpp_test::Rig;

constexpr std::uint32_t kMine = 0x11223344U;
constexpr std::uint32_t kPeer = 0xA1B2C3D4U;
constexpr std::uint32_t kHello = TPP_LINK_STATE_HELLO;

// Establishes with the nonces mine and peer, loses the session by its setup timeout (a
// new attempt: the source is asked), and returns the nonce of the first HELLO of that
// attempt.
std::uint32_t NextNonce(Rig& r, std::uint32_t mine, std::uint32_t peer) {
  r.Establish(mine, peer);
  r.now += 10000;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(r.State(), kHello);
  const Bytes h = r.Take();
  if (h.size() != 18U) {
    return 0;
  }
  return static_cast<std::uint32_t>(h[2]) | (static_cast<std::uint32_t>(h[3]) << 8) |
         (static_cast<std::uint32_t>(h[4]) << 16) |
         (static_cast<std::uint32_t>(h[5]) << 24);
}

TEST(Nonce, AFreshValueIsUsedAndTheSourceIsAskedOnce) {
  Rig r;
  r.nonces = {0x55667788U};
  EXPECT_EQ(NextNonce(r, kMine, kPeer), 0x55667788U);
  EXPECT_EQ(r.asked, 1U);
}

TEST(Nonce, ZeroGivesThePreviousPlusOne) {
  Rig r;  // the queue is empty: the source gives 0
  EXPECT_EQ(NextNonce(r, kMine, kPeer), kMine + 1U);
  EXPECT_EQ(r.asked, 1U) << "asked once, whatever it gave";
}

TEST(Nonce, ThePreviousOwnNonceGivesThePreviousPlusOne) {
  Rig r;
  r.nonces = {kMine};
  EXPECT_EQ(NextNonce(r, kMine, kPeer), kMine + 1U);
  EXPECT_EQ(r.asked, 1U);
}

TEST(Nonce, ThePeerNonceLastSeenGivesThePreviousPlusOne) {
  Rig r;
  r.nonces = {kPeer};
  EXPECT_EQ(NextNonce(r, kMine, kPeer), kMine + 1U);
  EXPECT_EQ(r.asked, 1U);
}

TEST(Nonce, PreviousPlusOneThatIsThePeerNonceAddsOneMore) {
  Rig r;
  EXPECT_EQ(NextNonce(r, kMine, kMine + 1U), kMine + 2U) << "the source gave 0";
  Rig q;
  q.nonces = {kMine + 1U};
  EXPECT_EQ(NextNonce(q, kMine, kMine + 1U), kMine + 2U)
      << "the source gave the peer nonce, which is also previous plus 1";
}

TEST(Nonce, WrapsPastZero) {
  Rig r;
  EXPECT_EQ(NextNonce(r, 0xFFFFFFFFU, kPeer), 1U) << "0xFFFFFFFF + 1 = 0 is forbidden";
  Rig q;
  q.nonces = {0xFFFFFFFFU};
  EXPECT_EQ(NextNonce(q, 0xFFFFFFFFU, kPeer), 1U) << "the source gave the previous nonce";
}

TEST(Nonce, ANullSourceCountsAsOneThatGivesZero) {
  Rig r(tpp_test::kBle, 20, false);
  EXPECT_EQ(NextNonce(r, kMine, kPeer), kMine + 1U);
  Rig q(tpp_test::kBle, 20, false);
  EXPECT_EQ(NextNonce(q, kMine, kMine + 1U), kMine + 2U);
  EXPECT_EQ(q.asked, 0U);
}

TEST(Nonce, EachNewAttemptAsksTheSourceOnce) {
  Rig r;
  r.nonces = {0x01010101U, 0x02020202U};
  EXPECT_EQ(NextNonce(r, kMine, kPeer), 0x01010101U);
  EXPECT_EQ(NextNonce(r, 0x01010101U, kPeer), 0x02020202U);
  EXPECT_EQ(r.asked, 2U);
}

TEST(Nonce, TheNonceInHelloOfTheFirstAttemptIsTheCallersAndAsksNothing) {
  Rig r;
  r.Up(kMine);
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_EQ(r.asked, 0U);
}

TEST(Nonce, TransportUpWithZeroRunsTheDueTimersThenRefuses) {
  Rig r;
  r.Up(kMine);
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U);
  r.now = 1500;
  EXPECT_EQ(tpp_link_transport_up(r.l(), 0, r.now), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_next_deadline(r.l()),
            static_cast<std::uint64_t>(TPP_LINK_NO_DEADLINE))
      << "the repeat timer ran: its HELLO waits";
  EXPECT_EQ(r.State(), kHello);
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  Rig closed;
  EXPECT_EQ(tpp_link_transport_up(closed.l(), 0, closed.now),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(closed.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_TRUE(closed.Take().empty());
}

}  // namespace
