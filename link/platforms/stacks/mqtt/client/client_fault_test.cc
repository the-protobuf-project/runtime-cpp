// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/client_fault_test.cc The faults of the minimal
 * MQTT client over 127.0.0.1: each ends the connection with its reason code, and the
 * keep-alive. The rig is in client_rig.hpp. @ingroup link_stacks */
#include "link/platforms/stacks/mqtt/client/client_rig.hpp"

namespace {

TEST_F(Rig, FaultsAreLostWithTheirReason) {
  Connect();
  Send(Connack());
  ASSERT_EQ(Next().kind, static_cast<uint32_t>(TPP_MQTT_EV_CONNACK));
  Bytes b(16);
  b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_puback(b.data(), 16, 77, 0, 0)));
  Send(b);  // a PUBACK for nothing
  const tpp_mqtt_event ev = Next();
  ASSERT_EQ(ev.kind, static_cast<uint32_t>(TPP_MQTT_EV_LOST));
  EXPECT_EQ(ev.reason, 0x82u);
  b = Read();  // and the client said so
  ASSERT_EQ(b.size(), 3u);
  EXPECT_EQ(b[2], 0x82);
  uint32_t id = 0;
  EXPECT_EQ(
      ops_.publish(ops_.user, reinterpret_cast<const uint8_t*>("t"), 1, nullptr, 0, &id),
      TPP_LINK_E_BAD_STATE);
}

TEST_F(Rig, BrokerDisconnectAndClosedConnection) {
  Connect();
  Send(Connack());
  ASSERT_EQ(Next().kind, static_cast<uint32_t>(TPP_MQTT_EV_CONNACK));
  Bytes b(16);
  b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_disconnect(b.data(), 16, 0x8E, 1)));
  Send(b);
  tpp_mqtt_event ev = Next();
  ASSERT_EQ(ev.kind, static_cast<uint32_t>(TPP_MQTT_EV_LOST));
  EXPECT_EQ(ev.reason, 0x8Eu);
  Connect();
  Send(Connack());
  ASSERT_EQ(Next().kind, static_cast<uint32_t>(TPP_MQTT_EV_CONNACK));
  close(peer_);
  peer_ = -1;
  ev = Next();
  ASSERT_EQ(ev.kind, static_cast<uint32_t>(TPP_MQTT_EV_LOST));
  EXPECT_EQ(ev.reason, 0u);
}

TEST_F(Rig, BigAndBrokenPacketsEndTheConnection) {
  Connect();
  Send(Connack());
  ASSERT_EQ(Next().kind, static_cast<uint32_t>(TPP_MQTT_EV_CONNACK));
  Bytes big(1000);  // above the read buffer of 556 bytes: never skipped, never cut
  big.resize(static_cast<size_t>(tpp_mqtt_peer_enc_publish(
      big.data(), 1000, 1, 5, reinterpret_cast<const uint8_t*>("a/b"), 3,
      Bytes(700, 7).data(), 700, nullptr, 0, 0, 0)));
  Send(big);
  tpp_mqtt_event ev = Next();
  ASSERT_EQ(ev.kind, static_cast<uint32_t>(TPP_MQTT_EV_LOST));
  EXPECT_EQ(ev.reason, 0x95u);
  Connect();
  Send({0x20, 0x03, 0x00, 0x00,
        0x05});  // a CONNACK whose properties are longer than the packet
  ev = Next();
  ASSERT_EQ(ev.kind, static_cast<uint32_t>(TPP_MQTT_EV_LOST));
  EXPECT_EQ(ev.reason, 0x81u);
}

TEST_F(Rig, KeepAliveAndTheMissingPingresp) {
  Connect(1);
  Send(Connack());
  ASSERT_EQ(Next().kind, static_cast<uint32_t>(TPP_MQTT_EV_CONNACK));
  bool got = false;
  Bytes b;
  for (int i = 0; i < 200 && b.empty(); i++) {
    tpp_mqtt_event ev;
    ASSERT_EQ(ops_.next(ops_.user, &ev), 0);
    pollfd pf = {peer_, POLLIN, 0};
    if (poll(&pf, 1, 10) == 1) {
      b = Read();
    }
  }
  ASSERT_EQ(b.size(), 2u);  // a PINGREQ after half the keep-alive of silence
  EXPECT_EQ(b[0], 0xC0);
  b.assign(4, 0);
  b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_pingresp(b.data(), 4)));
  Send(b);
  tpp_mqtt_event ev = {};
  for (int i = 0; i < 20; i++) {
    ops_.next(ops_.user, &ev);
  }
  EXPECT_EQ(ev.kind, 0u);  // the PINGRESP is nobody's event
  ev = Next(&got);  // the next PINGREQ goes unanswered: the keep-alive of 1 s passes
  ASSERT_TRUE(got);
  EXPECT_EQ(ev.kind, static_cast<uint32_t>(TPP_MQTT_EV_LOST));
  EXPECT_EQ(ev.reason, 0u);
}

}  // namespace
