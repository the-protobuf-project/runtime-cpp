// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/hello_test.cc The HELLO rules of spec.md section 8.2 in
 * states CLOSED and HELLO: sends, schedule, replies, stray rule, incompatible versions.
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

TEST(HelloUp, SendsOneHelloWithMyNonceAndNoEcho) {
  Rig r;
  ASSERT_TRUE(r.ok());
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_TRUE(r.Take().empty());
  r.Up(kMine);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_TRUE(r.Take().empty());
  EXPECT_COUNT(r, packets_out, 1U);
}

TEST(HelloUp, ZeroNonceAndSecondUpAreHandled) {
  Rig r;
  EXPECT_EQ(tpp_link_transport_up(r.l(), 0, r.now), TPP_LINK_E_INVALID_ARGUMENT);
  r.Up(kMine);
  EXPECT_EQ(tpp_link_transport_up(r.l(), 0x99U, r.now),
            TPP_LINK_OK);  // ignored outside CLOSED
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
}

TEST(HelloRepeat, ScheduleIs500_1000_2000_4000_4000) {
  Rig r;
  r.Up(kMine);
  const std::uint64_t t0 = r.now;
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  const std::uint64_t gaps[] = {500, 1000, 2000, 4000, 4000, 4000};
  std::uint64_t at = t0;
  for (std::uint64_t gap : gaps) {
    EXPECT_EQ(tpp_link_next_deadline(r.l()), at + gap);
    r.now = at + gap - 1;
    EXPECT_TRUE(r.Take().empty()) << "one ms early";
    r.now = at + gap;
    EXPECT_EQ(r.Take(), Hello(kMine, 0));
    at = r.now;
  }
}

TEST(HelloRepeat, CountsFromTheMomentTheHelloIsTaken) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  r.now += 700;  // the repeat was due at +500 but is taken late
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_EQ(tpp_link_next_deadline(r.l()), r.now + 1000);
}

TEST(HelloRepeat, TickAloneSendsNothingButMakesTheHelloAvailable) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  r.now += 500;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(r.Take(), Hello(kMine, 0));
  EXPECT_TRUE(r.Take().empty());
}

TEST(HelloReply, InHelloEveryHelloIsAnswered) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  for (int i = 0; i < 4; ++i) {
    EXPECT_EQ(r.Rx(Hello(kPeer, 0)), TPP_LINK_OK);
    EXPECT_EQ(r.Take(), Hello(kMine, kPeer));
  }
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1000U + 500U)
      << "a reply does not touch the schedule";
}

TEST(HelloReply, TheLastHelloOverwritesThePeerNonce) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(r.Rx(Hello(0x01020304U, 0)), TPP_LINK_OK);
  EXPECT_EQ(r.Rx(Hello(kPeer, 0)), TPP_LINK_OK);
  (void)r.Take();
  EXPECT_EQ(r.Take(), Bytes{});
  r.now += 500;
  EXPECT_EQ(r.Take(), Hello(kMine, kPeer));
}

TEST(HelloEstablish, EchoOfMyNonceEstablishesAndSendsOneHelloWithE) {
  Rig r;
  r.Up(kMine);
  (void)r.Take();
  EXPECT_EQ(r.Rx(Hello(kPeer, kMine)), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  EXPECT_EQ(r.Take(), Hello(kMine, kPeer, true));
  EXPECT_COUNT(r, drop_bad_hello, 0U);
}

TEST(HelloEstablish, ESetWhateverTheEOfTheHelloThatGotUsThere) {
  for (const bool e : {false, true}) {
    Rig r;
    r.Up(kMine);
    (void)r.Take();
    EXPECT_EQ(r.Rx(Hello(kPeer, kMine, e)), TPP_LINK_OK);
    EXPECT_EQ(r.Take(), Hello(kMine, kPeer, true));
  }
}

TEST(HelloEstablish, ExtraBytesAndNewerRangesAreAccepted) {
  for (const int v : {0x11, 0x21, 0x31, 0xF1}) {
    const std::uint8_t versions = static_cast<std::uint8_t>(v);
    Rig r;
    r.Up(kMine);
    (void)r.Take();
    Bytes h = Hello(kPeer, kMine, false, versions);
    h.push_back(0xDE);
    h.push_back(0xAD);
    EXPECT_EQ(r.Rx(h), TPP_LINK_OK);
    EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED))
        << static_cast<int>(versions);
  }
}

}  // namespace
