// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/client_test.cc The minimal MQTT client over
 * 127.0.0.1 against a broker that the test plays with the broker side of the codec
 * (peer.h). One thread: the test and the client take turns. @ingroup link_stacks */
#include "link/platforms/stacks/mqtt/client/client_rig.hpp"

namespace {

TEST_F(Rig, ConnectSubscribePublishAndAcks) {
  Connect();
  Send(Connack(TPP_MQTT_HAS_RECEIVE_MAX | TPP_MQTT_HAS_MAX_QOS | TPP_MQTT_HAS_WILDCARD));
  tpp_mqtt_event ev = Next();
  ASSERT_EQ(ev.kind, static_cast<uint32_t>(TPP_MQTT_EV_CONNACK));
  EXPECT_EQ(ev.connack.receive_max, 8u);
  const char f[] = "tpp/link/+/from-device";
  ASSERT_EQ(ops_.subscribe(ops_.user, reinterpret_cast<const uint8_t*>(f), sizeof f - 1),
            0);
  Bytes b = Read();
  tpp_mqtt_peer_subscribe s;
  ASSERT_EQ(tpp_mqtt_peer_dec_subscribe(b.data(), static_cast<uint32_t>(b.size()), &s),
            0);
  b.assign(16, 0);
  b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_suback(b.data(), 16, s.id, 1)));
  Send(b);
  ev = Next();
  ASSERT_EQ(ev.kind, static_cast<uint32_t>(TPP_MQTT_EV_SUBACK));
  EXPECT_EQ(ev.reason, 1u);
  uint32_t id = 0;
  const uint8_t pay[] = {1, 2, 3};
  ASSERT_EQ(
      ops_.publish(ops_.user, reinterpret_cast<const uint8_t*>("t/x"), 3, pay, 3, &id),
      0);
  b = Read();
  ASSERT_EQ(tpp_mqtt_peer_dec_other(b.data(), static_cast<uint32_t>(b.size()), &ev),
            TPP_MQTT_EV_MESSAGE);
  EXPECT_EQ(ev.id, id);
  b.assign(16, 0);
  b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_puback(b.data(), 16, id, 0x10, 0)));
  Send(b);
  ev = Next();
  ASSERT_EQ(ev.kind, static_cast<uint32_t>(TPP_MQTT_EV_PUBACK));
  EXPECT_EQ(ev.id, id);
  EXPECT_EQ(ev.reason, 0x10u);
  b.assign(64, 0);  // two PUBLISH packets in one write: both come, in order, and the ack
                    // is a packet of the client
  Bytes two;
  for (uint32_t i = 1; i <= 2; i++) {
    b.assign(64, 0);
    b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_publish(
        b.data(), 64, 1, 40 + i, reinterpret_cast<const uint8_t*>("a/b"), 3, pay, 3,
        nullptr, 0, 0, 0)));
    two.insert(two.end(), b.begin(), b.end());
  }
  Send(two);
  for (uint32_t i = 1; i <= 2; i++) {
    ev = Next();
    ASSERT_EQ(ev.kind, static_cast<uint32_t>(TPP_MQTT_EV_MESSAGE));
    EXPECT_EQ(ev.id, 40 + i);
    ASSERT_EQ(ops_.ack(ops_.user, ev.id), 0);
    b = Read();
    ASSERT_EQ(b.size(), 4u);
    EXPECT_EQ(b[0], 0x40);
    EXPECT_EQ(b[3], ev.id);
  }
}

}  // namespace
