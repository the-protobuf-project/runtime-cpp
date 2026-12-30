// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/mqtt/mqtt_seeds.cc The seed inputs of the MQTT target: every packet
 * the codec knows, each behind the byte that chooses its check. @ingroup link_fuzz */
#include <algorithm>

#include "link/fuzz/mqtt/mqtt_check.h"

#include "link/platforms/stacks/mqtt/client/peer.h"

namespace tpp_fuzz {
namespace {

using Seeds = std::vector<std::pair<std::string, Bytes>>;

// Adds a packet of n bytes (written in out) behind the check byte.
void Add(Seeds* s, const char* name, std::uint8_t check, const Bytes& out,
         std::int32_t n) {
  Bytes b = {check};
  b.insert(b.end(), out.begin(), out.begin() + std::max(n, 0));
  s->emplace_back(std::string("mqtt_") + name, b);
}

}  // namespace

/// The seed inputs: valid broker and client packets, varints and a stream, each with its
/// name.
Seeds MqttSeeds() {
  Seeds s;
  Bytes o(600);
  const std::uint32_t cap = 600;
  const tpp_mqtt_connack ca = {0, 0x3F, 16, 4096, 1, 1, 30, 10};
  const std::uint8_t user[] = {0x26, 0, 1, 'k', 0, 1, 'v'},
                     pf[] = {0x01, 1, 0x02, 0, 0, 1, 0, 0x03, 0, 1, 't', 0x0B, 5};
  const std::uint8_t topic[] = "tpp/link/dev-001/to-device", pay[] = {1, 2, 3, 4, 5};
  Add(&s, "connack", 0, o,
      tpp_mqtt_peer_enc_connack(o.data(), cap, &ca, 0, user, sizeof user));
  const tpp_mqtt_connack refused = {0x87, 0, 0, 0, 0, 0, 0, 0};
  Add(&s, "connack_refused", 0, o,
      tpp_mqtt_peer_enc_connack(o.data(), cap, &refused, 0, nullptr, 0));
  Add(&s, "suback", 0, o, tpp_mqtt_peer_enc_suback(o.data(), cap, 3, 1));
  Add(&s, "puback", 0, o, tpp_mqtt_peer_enc_puback(o.data(), cap, 4, 0x10, 1));
  Add(&s, "publish_q1", 0, o,
      tpp_mqtt_peer_enc_publish(o.data(), cap, 1, 5, topic, sizeof topic - 1, pay,
                                sizeof pay, pf, sizeof pf, 0, 0));
  Add(&s, "publish_q0", 0, o,
      tpp_mqtt_peer_enc_publish(o.data(), cap, 0, 0, topic, sizeof topic - 1, pay,
                                sizeof pay, user, sizeof user, 0, 1));
  Add(&s, "publish_q2", 0, o,
      tpp_mqtt_peer_enc_publish(o.data(), cap, 2, 6, topic, sizeof topic - 1, pay,
                                sizeof pay, nullptr, 0, 0, 0));
  Add(&s, "disconnect", 0, o, tpp_mqtt_peer_enc_disconnect(o.data(), cap, 0x8E, 1));
  Add(&s, "pingresp", 0, o, tpp_mqtt_peer_enc_pingresp(o.data(), cap));
  const tpp_mqtt_params p = {
      sizeof p,  0x00010003u, "a.b",
      "dev-001", "user",      reinterpret_cast<const std::uint8_t*>("pw"),
      2,         60,          16};
  Add(&s, "client_connect", 1, o, tpp_mqtt_enc_connect(o.data(), cap, &p));
  Add(&s, "client_subscribe", 1, o,
      tpp_mqtt_enc_subscribe(o.data(), cap, 2, topic, sizeof topic - 1));
  Add(&s, "client_publish", 1, o,
      tpp_mqtt_enc_publish(o.data(), cap, 7, topic, sizeof topic - 1, pay, sizeof pay));
  Add(&s, "client_puback", 1, o, tpp_mqtt_enc_puback(o.data(), cap, 9, 0x80));
  Add(&s, "client_ping", 1, o, tpp_mqtt_enc_pingreq(o.data(), cap));
  Add(&s, "client_disconnect", 1, o, tpp_mqtt_enc_disconnect(o.data(), cap, 0x82));
  Add(&s, "varint", 2, Bytes{0xFF, 0xFF, 0x7F}, 3);
  Add(&s, "varint_long", 2, Bytes{0x80, 0x80, 0x80, 0x80, 0x01}, 5);
  Bytes st;
  for (int i = 0; i < 3; i++) {
    const std::int32_t n = tpp_mqtt_peer_enc_publish(
        o.data(), cap, 1, static_cast<std::uint32_t>(i + 1), topic, sizeof topic - 1, pay,
        sizeof pay, nullptr, 0, 0, 0);
    st.insert(st.end(), o.begin(), o.begin() + n);
  }
  Add(&s, "stream", 3, st, static_cast<std::int32_t>(st.size()));
  return s;
}

}  // namespace tpp_fuzz
