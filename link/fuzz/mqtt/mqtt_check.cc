// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/mqtt/mqtt_check.cc The checks of the fuzz target of the MQTT 5 codec;
 * see mqtt_check.h. @ingroup link_fuzz */
#include "link/fuzz/mqtt/mqtt_check.h"

#include <algorithm>
#include <cstring>

#include "link/platforms/stacks/mqtt/client/peer.h"
#include "link/platforms/stacks/mqtt/client/wire.h"

namespace tpp_fuzz {
namespace {

// A packet that a broker sends: framed, decoded; the event must stay inside the bytes,
// and a message must survive its own encoding.
void CheckBrokerPacket(const std::uint8_t* d, std::size_t n) {
  Bytes pkt(d, d + n);  // exact: a read past the end is a sanitizer report
  std::uint32_t total = 0;
  const std::int32_t f =
      tpp_mqtt_frame(pkt.data(), static_cast<std::uint32_t>(n), &total);
  TPP_FUZZ_CHECK(f <= 1);
  if (f == 1) {
    TPP_FUZZ_CHECK(total >= 2);
  }
  tpp_mqtt_event ev;
  const std::int32_t k = tpp_mqtt_decode(pkt.data(), static_cast<std::uint32_t>(n), &ev);
  if (k < 0) {
    return;
  }
  TPP_FUZZ_CHECK(f == 1 && total == n);  // a packet that decodes is exactly one packet
  TPP_FUZZ_CHECK(k == TPP_MQTT_PONG ||
                 (k >= TPP_MQTT_EV_CONNACK && k <= TPP_MQTT_EV_LOST));
  if (k != TPP_MQTT_EV_MESSAGE) {
    return;
  }
  const std::uint8_t* lo = pkt.data();
  const std::uint8_t* hi = pkt.data() + n;
  TPP_FUZZ_CHECK(ev.topic >= lo && ev.topic + ev.topic_len <= hi && ev.payload >= lo &&
                 ev.payload + ev.payload_len <= hi);
  TPP_FUZZ_CHECK(ev.topic_len > 0 && ev.topic_len + ev.payload_len < n);
  Bytes out(n + 16);
  const std::int32_t m = tpp_mqtt_peer_enc_publish(
      out.data(), static_cast<std::uint32_t>(out.size()), ev.id != 0 ? 1 : 0, ev.id,
      ev.topic, ev.topic_len, ev.payload, ev.payload_len, nullptr, 0, 0, 0);
  TPP_FUZZ_CHECK(m > 0);
  tpp_mqtt_event again;
  Bytes exact(out.begin(), out.begin() + m);
  TPP_FUZZ_CHECK(tpp_mqtt_decode(exact.data(), static_cast<std::uint32_t>(m), &again) ==
                 TPP_MQTT_EV_MESSAGE);
  TPP_FUZZ_CHECK(again.id == ev.id && again.topic_len == ev.topic_len &&
                 again.payload_len == ev.payload_len);
  TPP_FUZZ_CHECK(std::memcmp(again.payload, ev.payload, ev.payload_len) == 0 &&
                 std::memcmp(again.topic, ev.topic, ev.topic_len) == 0);
}

// A packet that a client sends, read by the broker's side.
void CheckClientPacket(const std::uint8_t* d, std::size_t n) {
  Bytes pkt(d, d + n);
  tpp_mqtt_peer_connect c;
  tpp_mqtt_peer_subscribe s;
  tpp_mqtt_event ev;
  const std::uint32_t len = static_cast<std::uint32_t>(n);
  (void)tpp_mqtt_peer_dec_connect(pkt.data(), len, &c);
  (void)tpp_mqtt_peer_dec_subscribe(pkt.data(), len, &s);
  (void)tpp_mqtt_peer_dec_other(pkt.data(), len, &ev);
}

// A variable byte integer: what reads must be what writes, in the fewest bytes.
void CheckVarint(const std::uint8_t* d, std::size_t n) {
  Bytes b(d, d + std::min<std::size_t>(n, 8));
  std::uint32_t v = 0;
  const std::int32_t k =
      tpp_mqtt_get_varint(b.data(), static_cast<std::uint32_t>(b.size()), &v);
  if (k <= 0) {
    return;
  }
  std::uint8_t out[4];
  TPP_FUZZ_CHECK(tpp_mqtt_put_varint(out, 4, v) == k &&
                 std::memcmp(out, b.data(), static_cast<std::size_t>(k)) == 0);
}

// A stream cut at the places that the bytes name: the way the client assembles packets (a
// buffer of 600 bytes, a packet above it ends the connection).
void CheckStream(const std::uint8_t* d, std::size_t n) {
  if (n == 0) {
    return;
  }
  const std::size_t step = 1u + d[0] % 40u;
  Bytes rx;
  for (std::size_t at = 1; at < n;) {
    const std::size_t take = std::min(step, n - at);
    rx.insert(rx.end(), d + at, d + at + take);
    at += take;
    for (;;) {
      std::uint32_t total = 0;
      const std::int32_t f =
          tpp_mqtt_frame(rx.data(), static_cast<std::uint32_t>(rx.size()), &total);
      if (f < 0 || (f == 1 && total > 600)) {
        return;
      }
      if (f == 0 || total > rx.size()) {
        break;
      }
      tpp_mqtt_event ev;
      Bytes one(rx.begin(), rx.begin() + total);
      if (tpp_mqtt_decode(one.data(), total, &ev) < 0) {
        return;
      }
      rx.erase(rx.begin(), rx.begin() + total);
    }
    TPP_FUZZ_CHECK(rx.size() <= 600 + 5);
  }
}

}  // namespace

/// Checks one input: the first byte picks the broker packet, the client packet, the
/// varint or the stream check.
void CheckMqtt(const std::uint8_t* data, std::size_t size) {
  if (size == 0) {
    return;
  }
  switch (data[0] % 4) {
    case 0:
      CheckBrokerPacket(data + 1, size - 1);
      break;
    case 1:
      CheckClientPacket(data + 1, size - 1);
      break;
    case 2:
      CheckVarint(data + 1, size - 1);
      break;
    default:
      CheckStream(data + 1, size - 1);
      break;
  }
}

}  // namespace tpp_fuzz
