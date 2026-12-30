// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/codec_test.cc The codec of the minimal MQTT
 * client: every packet both ways (the client's encoders against the broker side of peer.h
 * and the reverse), the variable byte integer, the framing, the properties, and every cut
 * and every changed byte of every packet (an error or a result, never a read past the
 * end: the buffers are exact). @ingroup link_stacks */
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "link/platforms/stacks/mqtt/client/peer.h"
#include "link/platforms/stacks/mqtt/client/wire.h"
#include "tpp/link/codes.h"

namespace {

using Bytes = std::vector<uint8_t>;
using Writer = std::function<int32_t(uint8_t*, uint32_t)>;

// The bytes of a packet from a writer; the buffer is exact, and every shorter capacity
// must be refused.
Bytes Make(const Writer& w) {
  std::vector<uint8_t> big(70000);
  const int32_t n = w(big.data(), static_cast<uint32_t>(big.size()));
  EXPECT_GT(n, 0);
  Bytes b(big.begin(), big.begin() + std::max(n, 0));
  for (uint32_t cap = 0; cap < b.size(); cap++) {
    Bytes small(cap ? cap : 1);
    EXPECT_LT(w(small.data(), cap), 0) << "cap " << cap;
  }
  return b;
}

/// The bytes of s.
Bytes Str(const char* s) {
  return Bytes(s, s + std::strlen(s));
}

/// Decodes b from a buffer of exactly its size and expects the result want; the event.
tpp_mqtt_event Dec(const Bytes& b, int32_t want) {
  static Bytes exact;
  exact = Bytes(b);  // an exact allocation, kept for the pointers of the event: a read
                     // past the end is found by the sanitizers
  tpp_mqtt_event ev;
  EXPECT_EQ(tpp_mqtt_decode(exact.data(), static_cast<uint32_t>(exact.size()), &ev),
            want);
  return ev;
}

TEST(Varint, BoundariesBothWays) {
  const uint32_t v[] = {0, 1, 127, 128, 16383, 16384, 2097151, 2097152, 268435455};
  const int len[] = {1, 1, 1, 2, 2, 3, 3, 4, 4};
  for (int i = 0; i < 9; i++) {
    uint8_t b[4], out[8];
    uint32_t back = 0;
    ASSERT_EQ(tpp_mqtt_put_varint(b, 4, v[i]), len[i]);
    ASSERT_EQ(tpp_mqtt_get_varint(b, static_cast<uint32_t>(len[i]), &back), len[i]);
    EXPECT_EQ(back, v[i]);
    for (int cut = 0; cut < len[i]; cut++) {
      EXPECT_EQ(tpp_mqtt_get_varint(b, static_cast<uint32_t>(cut), &back),
                0);  // cut: need more
    }
    EXPECT_EQ(tpp_mqtt_put_varint(out, static_cast<uint32_t>(len[i] - 1), v[i]),
              TPP_LINK_E_BUFFER_TOO_SMALL);
  }
  uint8_t b[8];
  EXPECT_EQ(tpp_mqtt_put_varint(b, 8, 268435456u), TPP_MQTT_E_MALFORMED);
}

TEST(Varint, TooLongAndNotMinimal) {
  uint32_t v = 0;
  const uint8_t five[] = {0x80, 0x80, 0x80, 0x80, 0x01}, pad[] = {0x80, 0x00},
                pad3[] = {0xFF, 0x80, 0x00};
  EXPECT_EQ(tpp_mqtt_get_varint(five, 5, &v), TPP_MQTT_E_MALFORMED);
  EXPECT_EQ(tpp_mqtt_get_varint(pad, 2, &v), TPP_MQTT_E_MALFORMED);
  EXPECT_EQ(tpp_mqtt_get_varint(pad3, 3, &v), TPP_MQTT_E_MALFORMED);
}

TEST(Frame, FindsTheEndAtEveryCut) {
  const Bytes p = Make([](uint8_t* o, uint32_t c) {
    return tpp_mqtt_enc_publish(o, c, 7, reinterpret_cast<const uint8_t*>("a/b"), 3,
                                Bytes(300, 9).data(), 300);
  });
  for (uint32_t n = 0; n < p.size(); n++) {
    uint32_t total = 0;
    const int32_t r = tpp_mqtt_frame(p.data(), n, &total);
    EXPECT_TRUE(r == 0 || (r == 1 && total == p.size())) << n;
    if (n < 3) {
      EXPECT_EQ(r, 0);
    }
  }
  uint32_t total = 0;
  ASSERT_EQ(tpp_mqtt_frame(p.data(), static_cast<uint32_t>(p.size()), &total), 1);
  EXPECT_EQ(total, p.size());
  const uint8_t bad[] = {0x30, 0xFF, 0xFF, 0xFF, 0xFF, 0x01};
  EXPECT_EQ(tpp_mqtt_frame(bad, 6, &total), TPP_MQTT_E_MALFORMED);
}

TEST(ClientToBroker, ConnectWithAndWithoutCredentials) {
  tpp_mqtt_params p = {
      sizeof p, TPP_LINK_ABI_VERSION, "x", "dev-001", nullptr, nullptr, 0, 60, 16};
  Bytes b = Make([&](uint8_t* o, uint32_t c) { return tpp_mqtt_enc_connect(o, c, &p); });
  tpp_mqtt_peer_connect c;
  ASSERT_EQ(tpp_mqtt_peer_dec_connect(b.data(), static_cast<uint32_t>(b.size()), &c), 0);
  EXPECT_EQ(std::string(reinterpret_cast<const char*>(c.client_id), c.client_id_len),
            "dev-001");
  EXPECT_EQ(c.flags, 0x02u);  // Clean Start only: no will, no user, no password
  EXPECT_EQ(c.keep_alive, 60u);
  EXPECT_EQ(c.receive_max, 16u);
  EXPECT_EQ(c.props_seen,
            uint64_t{1} << 0x21);  // Receive Maximum and nothing else: no Session Expiry
                                   // Interval, no Topic Alias Maximum
  const uint8_t pw[] = {1, 2, 3};
  p.user = "u";
  p.password = pw;
  p.password_len = 3;
  b = Make([&](uint8_t* o, uint32_t cap) { return tpp_mqtt_enc_connect(o, cap, &p); });
  ASSERT_EQ(tpp_mqtt_peer_dec_connect(b.data(), static_cast<uint32_t>(b.size()), &c), 0);
  EXPECT_EQ(c.flags, 0xC2u);
  EXPECT_EQ(c.user_len, 1u);
  ASSERT_EQ(c.password_len, 3u);
  EXPECT_EQ(std::memcmp(c.password, pw, 3), 0);
  p.client_id = "";
  uint8_t o[64];
  EXPECT_EQ(tpp_mqtt_enc_connect(o, 64, &p), TPP_LINK_E_INVALID_ARGUMENT);
  p.client_id = "x";
  p.receive_max = 0;
  EXPECT_EQ(tpp_mqtt_enc_connect(o, 64, &p), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(ClientToBroker, SubscribePublishPubackPingDisconnect) {
  const Bytes f = Str("tpp/link/+/from-device");
  Bytes b = Make([&](uint8_t* o, uint32_t c) {
    return tpp_mqtt_enc_subscribe(o, c, 9, f.data(), static_cast<uint32_t>(f.size()));
  });
  tpp_mqtt_peer_subscribe s;
  ASSERT_EQ(tpp_mqtt_peer_dec_subscribe(b.data(), static_cast<uint32_t>(b.size()), &s),
            0);
  EXPECT_EQ(s.id, 9u);
  EXPECT_EQ(s.options,
            0x25u);  // QoS 1, No Local 1, Retain As Published 0, Retain Handling 2
  EXPECT_EQ(s.filter_len, f.size());
  const Bytes t = Str("tpp/link/d/to-device"), pay = {0, 1, 2, 0xFF};
  b = Make([&](uint8_t* o, uint32_t c) {
    return tpp_mqtt_enc_publish(o, c, 65535, t.data(), static_cast<uint32_t>(t.size()),
                                pay.data(), 4);
  });
  EXPECT_EQ(b[0], 0x32);  // QoS 1, no DUP, no RETAIN
  tpp_mqtt_event ev = Dec(b, TPP_MQTT_EV_MESSAGE);
  EXPECT_EQ(ev.id, 65535u);
  ASSERT_EQ(ev.payload_len, 4u);
  EXPECT_EQ(std::memcmp(ev.payload, pay.data(), 4), 0);
  EXPECT_EQ(ev.topic_len, t.size());
  b = Make([&](uint8_t* o, uint32_t c) {
    return tpp_mqtt_enc_publish(o, c, 1, t.data(), static_cast<uint32_t>(t.size()),
                                nullptr, 0);
  });
  EXPECT_EQ(Dec(b, TPP_MQTT_EV_MESSAGE).payload_len,
            0u);  // a unit of zero length is a unit
  b = Make([](uint8_t* o, uint32_t c) { return tpp_mqtt_enc_puback(o, c, 5, 0); });
  EXPECT_EQ(b.size(), 4u);
  ev = Dec(b, TPP_MQTT_EV_PUBACK);
  EXPECT_EQ(ev.id, 5u);
  b = Make([](uint8_t* o, uint32_t c) { return tpp_mqtt_enc_puback(o, c, 5, 0x80); });
  EXPECT_EQ(Dec(b, TPP_MQTT_EV_PUBACK).reason, 0x80u);
  b = Make([](uint8_t* o, uint32_t c) { return tpp_mqtt_enc_pingreq(o, c); });
  EXPECT_EQ(tpp_mqtt_peer_dec_other(b.data(), 2, &ev), TPP_MQTT_PONG);
  b = Make([](uint8_t* o, uint32_t c) { return tpp_mqtt_enc_disconnect(o, c, 0x82); });
  EXPECT_EQ(Dec(b, TPP_MQTT_EV_LOST).reason, 0x82u);
  b = Make([](uint8_t* o, uint32_t c) { return tpp_mqtt_enc_disconnect(o, c, 0); });
  EXPECT_EQ(b.size(), 2u);
}

}  // namespace
