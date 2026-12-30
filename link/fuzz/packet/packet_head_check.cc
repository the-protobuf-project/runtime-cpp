// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/packet/packet_head_check.cc CheckHead and CheckPacket: message
 * headers, the varint reader and writer, and the fragment room, on arbitrary bytes.
 * @ingroup link_fuzz */
#include <algorithm>

#include "link/fuzz/packet/packet_check.h"
#include "tpp/link/core/limits.h"
#include "tpp/link/core/packet/packet.h"

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

/** One header of kind k at the start of body: the fields, the size, and the rebuild
 * inside a whole DATA packet on channel 1. */
void CheckKind(u32 kind, const Bytes& body) {
  const std::uint8_t* data = body.empty() ? nullptr : body.data();
  const u32 len = static_cast<u32>(body.size());
  tpp_link_msg_head h;
  const std::int32_t rc = tpp_link_pkt_head(kind, data, len, &h);
  if (kind > (TPP_LINK_STREAMING != 0 ? TPP_LINK_KIND_RGRANT : TPP_LINK_KIND_CANCEL)) {
    TPP_FUZZ_CHECK(rc == TPP_LINK_E_UNSUPPORTED);
    return;
  }
  if (rc != TPP_LINK_OK) {
    TPP_FUZZ_CHECK(rc == TPP_LINK_E_INVALID_ARGUMENT);
    return;
  }
  TPP_FUZZ_CHECK(h.kind == kind && h.size >= 1u && h.size <= 9u && h.size <= len);
  const bool has_id = kind <= TPP_LINK_KIND_REQUEST;
  TPP_FUZZ_CHECK(has_id ? (h.id >= 1u && h.id <= 16383u) : h.id == 0);
  TPP_FUZZ_CHECK(kind == TPP_LINK_KIND_PUBLISH ? h.call_id == 0 : h.call_id >= 1u);
  TPP_FUZZ_CHECK(kind == TPP_LINK_KIND_REQUEST
                     ? (h.deadline_ms >= 1u && h.deadline_ms <= TPP_LINK_MAX_DEADLINE_MS)
                     : h.deadline_ms == 0);
  TPP_FUZZ_CHECK(kind == TPP_LINK_KIND_REPLY || h.status == 0);
  TPP_FUZZ_CHECK((kind != TPP_LINK_KIND_CANCEL && kind != TPP_LINK_KIND_END &&
                  kind != TPP_LINK_KIND_GRANT && kind != TPP_LINK_KIND_RGRANT) ||
                 h.size == len);  // no payload
  TPP_FUZZ_CHECK(kind == TPP_LINK_KIND_GRANT || kind == TPP_LINK_KIND_RGRANT ||
                 h.limit == 0);
  TPP_FUZZ_CHECK(data != nullptr);  // a header was read from it
  tpp_link_pkt p = {};
  p.body = data + h.size;
  p.body_len = len - h.size;
  p.channel = 1;
  p.kind = static_cast<std::uint8_t>(kind);
  Bytes want = {0x10, static_cast<std::uint8_t>(0x10u | kind),
                0};  // control, channel 1 and kind, seq 0
  want.insert(want.end(), body.begin(), body.end());
  Bytes out(want.size());
  u32 n = 0;
  const std::int32_t brc =
      tpp_link_pkt_put_data(&p, &h, out.data(), static_cast<u32>(out.size()), &n);
  TPP_FUZZ_CHECK(brc == TPP_LINK_OK ? (n == want.size() && out == want)
                                    : (brc == TPP_LINK_E_INVALID_ARGUMENT &&
                                       p.body_len > TPP_LINK_MAX_PACKET));
}

/** The varint reader with each limit 1..5, and the writer: minimal, round trip, exact
 * size. */
void CheckVarint(const Bytes& in) {
  const std::uint8_t* data = in.empty() ? nullptr : in.data();
  const u32 len = static_cast<u32>(in.size());
  for (u32 max = 1; max <= 5; ++max) {
    u32 value = 0;
    u32 used = 0;
    const std::int32_t rc = tpp_link_varint_get(data, len, max, &value, &used);
    if (rc != TPP_LINK_OK) {
      TPP_FUZZ_CHECK(rc == TPP_LINK_E_INVALID_ARGUMENT);
      continue;
    }
    TPP_FUZZ_CHECK(used >= 1u && used <= max && used <= len);
    Bytes buf(used);  // exact: the writer may not write past it
    u32 n = 0;
    TPP_FUZZ_CHECK(tpp_link_varint_put(value, buf.data(), used, &n) == TPP_LINK_OK &&
                   n == used);
    TPP_FUZZ_CHECK(std::equal(buf.begin(), buf.end(),
                              in.begin()));  // the reader accepts only the minimal form
    Bytes small(used - 1);
    TPP_FUZZ_CHECK(tpp_link_varint_put(value, small.data(), used - 1, &n) ==
                       TPP_LINK_E_BUFFER_TOO_SMALL &&
                   n == used);
    u32 more = 0;
    u32 more_used = 0;
    TPP_FUZZ_CHECK(max == 5 || (tpp_link_varint_get(data, len, max + 1, &more,
                                                    &more_used) == TPP_LINK_OK &&
                                more == value && more_used == used));
  }
  if (in.size() >= 4) {  // any value: put, then get
    const u32 v = in[0] | (static_cast<u32>(in[1]) << 8) |
                  (static_cast<u32>(in[2]) << 16) | (static_cast<u32>(in[3]) << 24);
    std::uint8_t buf[5];
    u32 n = 0;
    u32 back = 0;
    u32 used = 0;
    TPP_FUZZ_CHECK(tpp_link_varint_put(v, buf, 5, &n) == TPP_LINK_OK && n >= 1u &&
                   n <= 5u);
    TPP_FUZZ_CHECK(tpp_link_varint_get(buf, n, 5, &back, &used) == TPP_LINK_OK &&
                   back == v && used == n);
  }
}

/** The fragment room of tpp_link_pkt_room against the formula of packet.h, in 64-bit
 * arithmetic. */
void CheckRoom(const Bytes& in) {
  if (in.size() < 6) {
    return;
  }
  const u32 packet_size = (in[0] | (static_cast<u32>(in[1]) << 8)) +
                          (in.size() > 6 && in[6] == 0xFF ? 65536u : 0u);
  const u32 offset = in[2] | (static_cast<u32>(in[3]) << 8);
  const u32 head = in[4] | (static_cast<u32>(in[5]) << 8);
  u32 room = 0xDEADu;
  const std::int32_t rc = tpp_link_pkt_room(packet_size, offset, head, &room);
  const long long fixed =
      3LL + (offset >= 0x4000u ? 3 : (offset >= 0x80u ? 2 : 1)) + head;
  const bool in_range = offset <= 65534u && packet_size <= 65535u && head <= 65535u;
  if (in_range && packet_size > fixed) {
    TPP_FUZZ_CHECK(rc == TPP_LINK_OK && room == packet_size - fixed && room >= 1u);
  } else {
    TPP_FUZZ_CHECK(rc == TPP_LINK_E_INVALID_ARGUMENT && room == 0);
  }
}

}  // namespace

/// Checks the head parsers of every kind, the varint and the room on in.
void CheckHead(const Bytes& in) {
  const Bytes body(in.empty() ? in.end() : in.begin() + 1, in.end());
  for (u32 kind = 0; kind <= 4; ++kind) {
    CheckKind(kind, body);
  }
  if (!in.empty()) {
    CheckKind(in[0], body);
  }
  CheckVarint(in);
  CheckRoom(in);
}

/// Checks one input with the parser, the head checks and the builders.
void CheckPacket(const std::uint8_t* data, std::size_t size) {
  const Bytes in(data, data + size);  // a copy of exactly size bytes
  CheckParse(in);
  CheckHead(in);
  CheckBuild(in);
}

}  // namespace tpp_fuzz
