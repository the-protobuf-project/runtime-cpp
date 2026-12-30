// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/setup/peer_info_test.cc tpp_link_get_peer_info in every state (api.md
 * section 2, the paragraph after the code block): state is the current state; version and
 * the peer sizes come from the compatible HELLO of the current attempt; the agreement
 * fields come from the SETUP exchange; everything but state is cleared at a session loss,
 * a close and every entry into state HELLO. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {
namespace {

// What tpp_link_get_peer_info says now.
tpp_link_peer_info Info(Rig& r) {
  tpp_link_peer_info i = {};
  i.struct_size = sizeof(i);
  i.abi_version = TPP_LINK_ABI_VERSION;
  EXPECT_EQ(tpp_link_get_peer_info(r.l(), &i), TPP_LINK_OK);
  return i;
}

// Everything but the state is cleared.
void ExpectCleared(Rig& r, std::uint32_t state) {
  const tpp_link_peer_info i = Info(r);
  EXPECT_EQ(i.state, state);
  EXPECT_EQ(i.state, r.State());
  EXPECT_EQ(i.version, 0U);
  EXPECT_EQ(i.peer_max_packet, 0U);
  EXPECT_EQ(i.peer_max_message, 0U);
  EXPECT_EQ(i.peer_frag_window, 0U);
  EXPECT_EQ(i.agreed_names, 0U);
  EXPECT_EQ(i.schemas_equal, 0U);
  EXPECT_EQ(i.tx_codec, -1);
  EXPECT_EQ(i.rx_codec, -1);
  EXPECT_EQ(i.stream_window, 0U);
}

// The sizes of a HELLO; nothing agreed by SETUP yet.
void ExpectHello(Rig& r, std::uint32_t state, std::uint32_t packet, std::uint32_t message,
                 std::uint32_t window) {
  const tpp_link_peer_info i = Info(r);
  EXPECT_EQ(i.state, state);
  EXPECT_EQ(i.version, 1U);
  EXPECT_EQ(i.peer_max_packet, packet);
  EXPECT_EQ(i.peer_max_message, message);
  EXPECT_EQ(i.peer_frag_window, window);
  EXPECT_EQ(i.agreed_names, 0U) << "before the SETUP exchange";
  EXPECT_EQ(i.schemas_equal, 0U);
  EXPECT_EQ(i.tx_codec, -1);
  EXPECT_EQ(i.rx_codec, -1);
}

constexpr std::uint32_t kHello = TPP_LINK_STATE_HELLO;

TEST(PeerInfo, ClosedAndHelloBeforeAnyPeerHelloHoldNothing) {
  Rig r;
  ExpectCleared(r, TPP_LINK_STATE_CLOSED);
  ASSERT_EQ(tpp_link_transport_up(r.l(), 0x11223344U, r.now), TPP_LINK_OK);
  ExpectCleared(r, kHello);
}

TEST(PeerInfo, InHelloTheCompatibleHelloIsRecordedAndALaterOneReplacesIt) {
  Rig r;
  ASSERT_EQ(tpp_link_transport_up(r.l(), 0x11223344U, r.now), TPP_LINK_OK);
  Bytes first = r.PeerHello(false);
  for (std::size_t i = 6; i < 10; ++i) {
    first[i] =
        0x00;  // echo 0: the peer has not seen my nonce, so this side stays in HELLO
  }
  EXPECT_EQ(r.Rx(first), TPP_LINK_OK);
  ExpectHello(r, kHello, 244, 256, 4);
  Bytes later = first;
  later[10] = 0x80;  // max_packet 128
  later[13] = 0x02;  // max_message 512
  later[14] = 2;     // frag_window 2
  EXPECT_EQ(r.Rx(later), TPP_LINK_OK);
  ExpectHello(r, kHello, 128, 512, 2);
}

TEST(PeerInfo, AnIncompatibleHelloRecordsNothing) {
  Rig r;
  ASSERT_EQ(tpp_link_transport_up(r.l(), 0x11223344U, r.now), TPP_LINK_OK);
  Bytes h = r.PeerHello(false);
  h[1] = 0x22;
  EXPECT_EQ(r.Rx(h), TPP_LINK_OK);
  ExpectCleared(r, kHello);
}

TEST(PeerInfo, EstablishedHasTheSizesAndNoAgreementYet) {
  Rig r;
  r.Establish();
  ExpectHello(r, TPP_LINK_STATE_ESTABLISHED, 244, 256, 4);
}

TEST(PeerInfo, OpenHasTheAgreementOfTheSetupExchange) {
  Rig r;
  r.Open();
  const tpp_link_peer_info i = Info(r);
  EXPECT_EQ(i.state, static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  EXPECT_EQ(i.version, 1U);
  EXPECT_EQ(i.peer_max_packet, 244U);
  EXPECT_EQ(i.agreed_names, 3U);
  EXPECT_EQ(i.schemas_equal, 1U);
  EXPECT_EQ(i.tx_codec, TPP_LINK_CODEC_PROTOBUF);
  EXPECT_EQ(i.rx_codec, TPP_LINK_CODEC_PROTOBUF);
}

// ABI 1.1 appended the peer's stream_window; a build without streaming keeps no
// capability bits but RELIABLE, so it reads 0 there.
TEST(PeerInfo, TheStreamWindowOfThePeerIsTheHighNibbleOfItsHello) {
  RigConfig rc;
  rc.peer_caps = 0x61;  // W = 6, RELIABLE
  Rig r(rc);
  EXPECT_EQ(Info(r).stream_window, 0U) << "no HELLO seen yet";
  r.Open();
  EXPECT_EQ(Info(r).stream_window, TPP_LINK_STREAMING ? 6U : 0U);
  EXPECT_EQ(Info(r).reserved2, 0U);
  EXPECT_EQ(r.Close(0), TPP_LINK_OK);
  ExpectCleared(r, TPP_LINK_STATE_CLOSED);
}

// A caller of ABI 1.0 passes 48 bytes: it gets exactly those, and nothing after them is
// written.
TEST(PeerInfo, ACallerOfAbi10GetsTheFirst48BytesOnly) {
  Rig r;
  r.Open();
  tpp_link_peer_info i = {};
  i.struct_size = 48;
  i.abi_version = TPP_LINK_ABI_VERSION;
  i.stream_window = i.reserved2 = 0xA5A5A5A5U;
  ASSERT_EQ(tpp_link_get_peer_info(r.l(), &i), TPP_LINK_OK);
  EXPECT_EQ(i.struct_size, 48U);
  EXPECT_EQ(i.state, static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  EXPECT_EQ(i.stream_window, 0xA5A5A5A5U) << "outside the 48 bytes: not written";
  EXPECT_EQ(i.reserved2, 0xA5A5A5A5U);
}

TEST(PeerInfo, ACloseClearsEverythingButTheState) {
  Rig r;
  r.Open();
  EXPECT_EQ(r.Close(0), TPP_LINK_OK);
  ExpectCleared(r, TPP_LINK_STATE_CLOSED);
}

TEST(PeerInfo, TransportDownAndTheNextUpClearEverythingButTheState) {
  Rig r;
  r.Open();
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  ExpectCleared(r, TPP_LINK_STATE_CLOSED);
  ASSERT_EQ(tpp_link_transport_up(r.l(), 0x21212121U, r.now), TPP_LINK_OK);
  ExpectCleared(r, kHello);
}

TEST(PeerInfo, ASessionLostBySetupTimeoutClearsEverythingButTheState) {
  Rig r;
  r.Establish();
  ExpectHello(r, TPP_LINK_STATE_ESTABLISHED, 244, 256, 4);
  r.At(r.now + 10000);
  ExpectCleared(r, kHello);
}

TEST(PeerInfo, APeerRestartKeepsTheSizesOfTheNewHelloButNotTheAgreement) {
  Rig r;
  r.Open();
  Bytes restarted = r.PeerHello(true);  // a new peer nonce that echoes my nonce
  restarted[2] = 0x0D;
  restarted[3] = 0x0C;
  restarted[4] = 0x0B;
  restarted[5] = 0x0A;
  restarted[10] = 0x80;
  EXPECT_EQ(r.Rx(restarted), TPP_LINK_OK);
  EXPECT_EQ(r.Events(TPP_LINK_EV_LOST), 1U);
  ExpectHello(r, kHello, 128, 256, 4);
}

}  // namespace
}  // namespace tpp_test
