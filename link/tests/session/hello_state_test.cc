// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/hello_state_test.cc State HELLO and transport up (spec.md
 * section 8.2 and 8.5): the incompatible nonce is forgotten at every entry into HELLO;
 * the repeat timer has no deadline while its HELLO is pending; one taken HELLO counts for
 * every cause that asked for it; transport up discards a queued CLOSE.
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
constexpr std::uint64_t kNoDeadline = TPP_LINK_NO_DEADLINE;
const Bytes kStray = {0x12, 0x10, 0x00, 0x20,
                      0x01};  // a DATA packet that parses (channel 1, id 32, ACKREQ)

// A peer with no common version, once: one event more.
void Incompatible(Rig& r, std::uint32_t events) {
  EXPECT_EQ(r.Rx(Hello(kPeer, 0, false, 0x22)), TPP_LINK_OK);
  EXPECT_EQ(r.Events(TPP_LINK_EV_INCOMPATIBLE), events);
}

TEST(Incompatible, ANonceIsForgottenAtTransportUpAndAtASessionLost) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  Incompatible(r, 1U);
  EXPECT_FALSE(r.Take().empty()) << "the one reply";
  Incompatible(r, 1U);
  EXPECT_TRUE(r.Take().empty()) << "told once, answered once per nonce";
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  r.Up(0x21212121U);
  (void)r.Take();
  Incompatible(r, 2U);  // entry into HELLO by transport up
  EXPECT_EQ(r.Rx(Hello(0x0C0C0C0CU, 0x21212121U)), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  r.now += 10000;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now),
            TPP_LINK_OK);  // setup_timeout: a session lost, entry into HELLO
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  Incompatible(r, 3U);
}

TEST(HelloDeadline, NoneWhileTheScheduleHelloWaitsThenTakeTimePlusInterval) {
  Rig r;
  r.Up(kMine);
  EXPECT_EQ(tpp_link_next_deadline(r.l()), kNoDeadline)
      << "the first HELLO of the attempt waits";
  EXPECT_FALSE(r.Take().empty());
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U);
  r.now = 1500;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_next_deadline(r.l()), kNoDeadline)
      << "the repeat is due and its HELLO is pending";
  r.now = 1560;  // taken late
  EXPECT_FALSE(r.Take().empty());
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1560U + 1000U);
}

TEST(HelloTaken, OneHelloCountsForTheRepeatAndForTheStrayThatAskedForIt) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  r.now = 1500;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);  // the repeat asks for a HELLO
  EXPECT_EQ(r.Rx(kStray),
            TPP_LINK_OK);  // a stray asks for the same one: no stray HELLO was taken yet
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_TRUE(r.Take().empty()) << "one HELLO for both causes";
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U + 1000U) << "it was the repeat's too";
  r.now = 1550;
  EXPECT_EQ(r.Rx(kStray), TPP_LINK_OK);
  EXPECT_TRUE(r.Take().empty())
      << "50 ms after the last stray-caused HELLO, which was that one";
  r.now = 1600;
  EXPECT_EQ(r.Rx(kStray), TPP_LINK_OK);
  EXPECT_EQ(r.Take(), Hello(kMine, 0)) << "100 ms after it";
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U + 1000U)
      << "a stray-caused HELLO does not touch the schedule";
}

TEST(HelloTaken, AStrayBlockedByItsLimitDoesNotMakeThePendingHelloStrayCaused) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  r.now = 1450;
  EXPECT_EQ(r.Rx(kStray), TPP_LINK_OK);
  EXPECT_EQ(r.Take(), Hello(kMine, 0)) << "stray-caused, taken at 1450";
  r.now = 1500;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);  // the repeat asks for a HELLO
  r.now = 1520;
  EXPECT_EQ(r.Rx(kStray),
            TPP_LINK_OK);  // 70 ms after the last stray-caused HELLO: it asks for nothing
  EXPECT_EQ(r.Take(), Hello(kMine, 0)) << "the repeat's HELLO, not stray-caused";
  r.now = 1560;
  EXPECT_EQ(r.Rx(kStray),
            TPP_LINK_OK);  // 110 ms after the one of 1450 (it would be 40 ms after 1520)
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
}

TEST(HelloDeadline,
     AHelloOfTheReplyOrTheStrayRuleLeavesTheRepeatDeadlineWhilePendingAndAfterTaken) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();  // the repeat is at 1500
  r.now = 1200;
  EXPECT_EQ(r.Rx(kStray), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U)
      << "a stray HELLO is pending: the deadline stays";
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U);
  r.now = 1300;
  EXPECT_EQ(r.Rx(Hello(kPeer, 0)), TPP_LINK_OK);  // the reply rule asks for a HELLO
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U)
      << "a reply HELLO is pending: the deadline stays";
  EXPECT_EQ(r.Take(), Hello(kMine, kPeer));
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U);
}

TEST(HelloDeadline,
     ARepeatThatFallsDueWhileAStrayHelloWaitsHidesTheDeadlineAndTheHelloIsTheRepeatsToo) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  r.now = 1400;
  EXPECT_EQ(r.Rx(kStray), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U);
  r.now = 1500;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_next_deadline(r.l()), kNoDeadline)
      << "the schedule asks for the pending HELLO too";
  EXPECT_FALSE(r.Take().empty());
  EXPECT_TRUE(r.Take().empty());
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1500U + 1000U);
}

TEST(CloseThenUp, TransportUpDiscardsAQueuedCloseThatWasNotTaken) {
  Rig r;
  r.Establish(kMine, kPeer);
  EXPECT_EQ(tpp_link_close(r.l(), 7, r.now), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  r.Up(0x31313131U);
  EXPECT_EQ(r.Take(), Hello(0x31313131U, 0))
      << "the first unit of the new attempt, not the CLOSE";
  EXPECT_TRUE(r.Take().empty());
  EXPECT_EQ(r.Events(TPP_LINK_EV_LOST), 0U);
}

TEST(CloseThenUp, ATakenCloseIsNotAnythingToDiscard) {
  Rig r;
  r.Establish(kMine, kPeer);
  EXPECT_EQ(tpp_link_close(r.l(), 7, r.now), TPP_LINK_OK);
  EXPECT_EQ(r.Take(), (Bytes{0x10, 0x02, 0x00, 0x07}));
  r.Up(0x31313131U);
  EXPECT_EQ(r.Take(), Hello(0x31313131U, 0));
  EXPECT_TRUE(r.Take().empty());
}

}  // namespace
