// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/restart_test.cc ESTABLISHED: the restart test, the HELLO
 * rate, frozen sizes, setup timeout, session loss, transport down and local close
 * (spec.md 8.2, 8.5-8.7). @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/session/rig.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Hello;
using tpp_test::Rig;

constexpr std::uint32_t kMine = 0x11223344U;
constexpr std::uint32_t kPeer = 0xA1B2C3D4U;
constexpr std::uint32_t kEstablished = TPP_LINK_STATE_ESTABLISHED;

// The first unit that is a HELLO (the SETUP of another module may come first or after),
// else empty.
Bytes TakeHello(Rig& r) {
  for (int i = 0; i < 4; ++i) {
    const Bytes b = r.Take();
    if (b.empty() || ((b[0] >> 4) & 3U) == 0U) {
      return b;
    }
  }
  return {};
}

/// Takes every unit in flight off the rig.
void Drain(Rig& r) {
  while (!r.Take().empty()) {}
}

/// A rig with an established session and nothing left to send.
struct Est : Rig {
  Est() {
    Establish(kMine, kPeer);
    EXPECT_EQ(State(), kEstablished);
    EXPECT_EQ(TakeHello(*this), Hello(kMine, kPeer, true));
    Drain(*this);
  }
};

TEST(Restart, PeerRestartedWhenItsHelloEchoesMyNonce) {
  Est r;
  r.nonces = {0x99999999U};
  EXPECT_EQ(r.Rx(Hello(0x0BADBEEFU, kMine)), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  ASSERT_EQ(r.Events(TPP_LINK_EV_LOST), 1U);
  EXPECT_EQ(r.seen.back().arg, TPP_LINK_LOST_PEER_RESTART);
  EXPECT_COUNT(r, sessions_lost, 1U);
  EXPECT_EQ(TakeHello(r), Hello(0x99999999U, 0x0BADBEEFU))
      << "step 3 records the peer, step 5 answers";
}

TEST(Restart, RestartEchoingTheNewNonceEstablishesAgainAtOnce) {
  Est r;
  r.nonces = {0x99999999U};
  EXPECT_EQ(r.Rx(Hello(0x0BADBEEFU, kMine)), TPP_LINK_OK);
  (void)TakeHello(r);
  EXPECT_EQ(r.Rx(Hello(0x0BADBEEFU, 0x99999999U, true)), TPP_LINK_OK);
  EXPECT_EQ(r.State(), kEstablished);
  EXPECT_EQ(TakeHello(r), Hello(0x99999999U, 0x0BADBEEFU, true));
}

TEST(Restart, AHelloThatDoesNotEchoMyNonceNeverResetsASession) {
  Est r;
  r.now += 100;
  EXPECT_EQ(r.Rx(Hello(0x0BADBEEFU, 0)), TPP_LINK_OK);
  EXPECT_EQ(r.State(), kEstablished);
  EXPECT_EQ(r.Events(TPP_LINK_EV_LOST), 0U);
  EXPECT_EQ(TakeHello(r), Hello(kMine, kPeer, true))
      << "the echo is the current peer nonce";
}

TEST(HelloRate, ReplyRuleAndStep2bShareOneHelloPer100Ms) {
  Est r;
  r.now += 99;
  EXPECT_EQ(r.Rx(Hello(kPeer, 0)), TPP_LINK_OK);  // E = 0: the reply rule wants a HELLO
  EXPECT_TRUE(TakeHello(r).empty()) << "not sent, not delayed";
  r.now += 1;
  EXPECT_EQ(r.Rx(Hello(kPeer, 0)), TPP_LINK_OK);
  EXPECT_EQ(TakeHello(r), Hello(kMine, kPeer, true));
  r.now += 50;
  EXPECT_EQ(r.Rx(Hello(0x0BADBEEFU, 0)), TPP_LINK_OK);  // step 2(b), 50 ms after the last
  EXPECT_TRUE(TakeHello(r).empty());
  r.now += 50;
  EXPECT_EQ(r.Rx(Hello(0x0BADBEEFU, 0)), TPP_LINK_OK);
  EXPECT_EQ(TakeHello(r), Hello(kMine, kPeer, true));
}

TEST(HelloRate, AnEchoWithEAnswersNothing) {
  Est r;
  r.now += 500;
  EXPECT_EQ(r.Rx(Hello(kPeer, kMine, true)), TPP_LINK_OK);
  EXPECT_TRUE(TakeHello(r).empty());
}

TEST(HelloRate, TheHelloIsNotRepeatedInEstablished) {
  Est r;
  for (int i = 0; i < 9; ++i) {  // up to just before the setup timeout
    r.now += 1000;
    EXPECT_TRUE(TakeHello(r).empty());
  }
}

TEST(Established, OwnNonceIsDroppedBeforeTheRestartTest) {
  Est r;
  r.now += 500;
  EXPECT_EQ(r.Rx(Hello(kMine, kMine)), TPP_LINK_OK);
  EXPECT_EQ(r.State(), kEstablished);
  EXPECT_COUNT(r, drop_bad_hello, 1U);
  EXPECT_TRUE(TakeHello(r).empty());
}

TEST(Established, SizesAreFrozenAndLaterHellosIgnored) {
  Est r;
  tpp_link_peer_info info = {};
  info.struct_size = sizeof(info);
  info.abi_version = TPP_LINK_ABI_VERSION;
  ASSERT_EQ(tpp_link_get_peer_info(r.l(), &info), TPP_LINK_OK);
  EXPECT_EQ(info.peer_max_packet, 244U);
  r.now += 500;
  EXPECT_EQ(r.Rx(Hello(kPeer, kMine, true, 0x11, 100)), TPP_LINK_OK);
  info.struct_size = sizeof(info);
  info.abi_version = TPP_LINK_ABI_VERSION;
  ASSERT_EQ(tpp_link_get_peer_info(r.l(), &info), TPP_LINK_OK);
  EXPECT_EQ(info.peer_max_packet, 244U);
  EXPECT_EQ(info.state, kEstablished);
}

TEST(Established, SetupTimeoutLosesTheSessionAndStartsHello) {
  Est r;
  r.nonces = {0x42424242U};
  // The SETUP was taken at 1000 and waits for its ACK: its retransmission timer (2000 ms,
  // both sides RELIABLE, spec.md 6.5) is the next deadline; setup_timeout (10000 ms) is
  // the later one and still ends the session at 11000.
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 1000U + 2000U);
  r.now = 3000;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  EXPECT_FALSE(r.Take().empty()) << "the SETUP is sent again";
  EXPECT_COUNT(r, retransmits, 1U);
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 3000U + 4000U) << "the timeout doubles";
  EXPECT_EQ(r.State(), kEstablished);
  r.now = 11000 - 1;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(r.State(), kEstablished);
  r.now = 11000;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  ASSERT_EQ(r.Events(TPP_LINK_EV_LOST), 1U);
  EXPECT_EQ(r.seen.back().arg, TPP_LINK_LOST_SETUP_TIMEOUT);
  EXPECT_EQ(TakeHello(r), Hello(0x42424242U, 0)) << "echo 0 after a loss";
  EXPECT_EQ(tpp_link_next_deadline(r.l()), 11500U);
}

TEST(Established, TransportDownIsASessionLostWithItsCause) {
  Est r;
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  ASSERT_EQ(r.Events(TPP_LINK_EV_LOST), 1U);
  EXPECT_EQ(r.seen.back().arg, TPP_LINK_LOST_TRANSPORT_DOWN);
  EXPECT_TRUE(r.Take().empty());
  EXPECT_EQ(tpp_link_next_deadline(r.l()),
            static_cast<std::uint64_t>(TPP_LINK_NO_DEADLINE));
}

TEST(Established, LocalCloseQueuesOneClosePacketAndRaisesNothing) {
  Est r;
  EXPECT_EQ(tpp_link_close(r.l(), 7, r.now), TPP_LINK_OK);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_EQ(r.Take(), (Bytes{0x10, 0x02, 0x00, 0x07}));
  EXPECT_TRUE(r.Take().empty());
  EXPECT_EQ(r.Events(TPP_LINK_EV_LOST), 0U);
  EXPECT_COUNT(r, sessions_lost, 1U);
}

TEST(Established, ACloseThenDownTakesTheCloseAwayAndANewUpStartsClean) {
  Est r;
  EXPECT_EQ(tpp_link_close(r.l(), 0, r.now), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  EXPECT_TRUE(r.Take().empty());
  r.Up(0x31313131U);
  EXPECT_EQ(r.Take(), Hello(0x31313131U, 0));
}

}  // namespace
