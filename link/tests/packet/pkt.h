// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/packet/pkt.h Helpers of the packet tests: parse on an exact-size copy
 * (so a read past the end is caught by the sanitizers), and builders that return the
 * bytes. @ingroup link_tests */
#ifndef TPP_TESTS_PACKET_PKT_H_
#define TPP_TESTS_PACKET_PKT_H_

#include <cstdint>

#include "link/tests/frame/hex.h"
#include "tpp/link/core/packet/packet.h"

namespace tpp_test {

/// The result of a parse. body is a copy of the bytes at pkt.body (pkt.body itself points
/// into a buffer that is gone).
struct Parsed {
  /// The result of tpp_link_pkt_parse.
  std::int32_t rc = 0;
  /// The parsed packet.
  tpp_link_pkt pkt = {};
  /// A copy of the body of the packet.
  Bytes body;
};

/// Parses in.
inline Parsed Parse(const Bytes& in) {
  const Bytes copy(in);  // exact size: its end is the end of the heap block
  Parsed r;
  r.rc = tpp_link_pkt_parse(copy.data(), static_cast<std::uint32_t>(copy.size()), &r.pkt);
  if (r.rc == TPP_LINK_OK && r.pkt.body != nullptr) {
    r.body.assign(r.pkt.body, r.pkt.body + r.pkt.body_len);
  }
  r.pkt.body = nullptr;
  return r;
}

/// The drop reason of a packet that must fail to parse (0 if it parsed).
inline std::uint32_t Drop(const Bytes& in) {
  const Parsed r = Parse(in);
  return r.rc == TPP_LINK_OK ? 0u : r.pkt.drop;
}

/// A DATA packet with the given fields.
inline tpp_link_pkt Data(std::uint8_t flags, std::uint8_t channel, std::uint8_t kind,
                         std::uint8_t seq, const Bytes& payload) {
  tpp_link_pkt p = {};
  p.type = TPP_LINK_PT_DATA;
  p.flags = flags;
  p.channel = channel;
  p.kind = kind;
  p.seq = seq;
  p.body = payload.data();
  p.body_len = static_cast<std::uint32_t>(payload.size());
  return p;
}

/// A message header with the given fields.
inline tpp_link_msg_head Head(std::uint8_t kind, std::uint16_t id, std::uint16_t call_id,
                              std::uint32_t deadline, std::uint8_t status) {
  tpp_link_msg_head h = {};
  h.kind = kind;
  h.id = id;
  h.call_id = call_id;
  h.deadline_ms = deadline;
  h.status = status;
  return h;
}

/// The packet built from p and h (h may be null), or empty with *rc set when the builder
/// refused.
inline Bytes BuildData(const tpp_link_pkt& p, const tpp_link_msg_head* h,
                       std::int32_t* rc = nullptr) {
  Bytes out(70000);
  std::uint32_t len = 0;
  const std::int32_t r = tpp_link_pkt_put_data(
      &p, h, out.data(), static_cast<std::uint32_t>(out.size()), &len);
  if (rc != nullptr) {
    *rc = r;
  }
  out.resize(r == TPP_LINK_OK ? len : 0);
  return out;
}

/// Builds an ACK from p.
inline Bytes BuildAck(const tpp_link_pkt& p, std::int32_t* rc = nullptr) {
  Bytes out(16);
  std::uint32_t len = 0;
  const std::int32_t r =
      tpp_link_pkt_put_ack(&p, out.data(), static_cast<std::uint32_t>(out.size()), &len);
  if (rc != nullptr) {
    *rc = r;
  }
  out.resize(r == TPP_LINK_OK ? len : 0);
  return out;
}

/// Builds a HELLO from p.
inline Bytes BuildHello(const tpp_link_pkt& p, std::int32_t* rc = nullptr) {
  Bytes out(32);
  std::uint32_t len = 0;
  const std::int32_t r = tpp_link_pkt_put_hello(
      &p, out.data(), static_cast<std::uint32_t>(out.size()), &len);
  if (rc != nullptr) {
    *rc = r;
  }
  out.resize(r == TPP_LINK_OK ? len : 0);
  return out;
}

/// A valid HELLO to start from: A of X3 (versions 11, RELIABLE, 244, 1024, window 8, 3
/// names).
inline tpp_link_pkt HelloA() {
  tpp_link_pkt p = {};
  p.type = TPP_LINK_PT_HELLO;
  p.versions = 0x11;
  p.my_nonce = 0x11223344u;
  p.max_packet = 244;
  p.max_message = 1024;
  p.frag_window = 8;
  p.capabilities = 1;
  p.names_count = 3;
  return p;
}

}  // namespace tpp_test

#endif  // TPP_TESTS_PACKET_PKT_H_
