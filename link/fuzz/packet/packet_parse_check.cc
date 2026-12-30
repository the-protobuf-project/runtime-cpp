// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/packet/packet_parse_check.cc CheckParse: tpp_link_pkt_parse on
 * arbitrary bytes, the fields it reports, and the rebuild with the builders.
 * @ingroup link_fuzz */
#include <algorithm>
#include <cstring>

#include "link/fuzz/packet/packet_check.h"
#include "tpp/link/core/limits.h"
#include "tpp/link/core/packet/packet.h"

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

/** The size of the minimal varint of v. */
u32 VarintSize(u32 v) {
  u32 n = 1;
  for (; v >= 0x80u; v >>= 7) {
    ++n;
  }
  return n;
}

/// Reads n bytes, little-endian.
u32 Le(const std::uint8_t* b, int n) {
  u32 v = 0;
  for (int i = n - 1; i >= 0; --i) {
    v = (v << 8) | b[i];
  }
  return v;
}

/** The drop reasons of a failed parse (spec.md section 3.6). */
bool KnownDrop(u32 d) {
  return d == TPP_LINK_C_BAD_FORMAT || d == TPP_LINK_C_BAD_TYPE ||
         d == TPP_LINK_C_RESERVED_FLAG || d == TPP_LINK_C_TRUNCATED ||
         d == TPP_LINK_C_BAD_VARINT || d == TPP_LINK_C_BAD_FRAGMENT ||
         d == TPP_LINK_C_BAD_HELLO;
}

/**
 * Runs a builder into a buffer of exactly want bytes (an overrun is a sanitizer finding).
 * When it succeeds it wrote want bytes, and with one byte less it says BUFFER_TOO_SMALL
 * and *len is the size needed. Returns the result of the first call.
 */
template <class Build> std::int32_t BuildExact(Build build, u32 want, Bytes* out) {
  Bytes buf(want);
  u32 n = 0xDEADu;
  const std::int32_t rc = build(buf.data(), want, &n);
  if (rc != TPP_LINK_OK) {
    return rc;
  }
  TPP_FUZZ_CHECK(n == want);
  Bytes small(want - 1);
  n = 0xDEADu;
  TPP_FUZZ_CHECK(build(small.data(), want - 1, &n) == TPP_LINK_E_BUFFER_TOO_SMALL);
  TPP_FUZZ_CHECK(n == want);
  *out = buf;
  return rc;
}

/** True when a DATA builder may refuse a parsed packet: a fragment with no payload, or
 * more payload than total_len. */
bool Refusable(const tpp_link_pkt& p, u32 payload_len) {
  const bool frag = (p.flags & TPP_LINK_PF_FRAG) != 0;
  return payload_len > TPP_LINK_MAX_PACKET ||
         (frag && (payload_len == 0 || (p.offset == 0 && payload_len > p.total_len)));
}

/// Checks a parsed DATA packet against its bytes: flags, channel, kind, sequence, the
/// fragment fields and the body.
void CheckData(const Bytes& in, const tpp_link_pkt& p) {
  const std::uint8_t* b = in.data();
  const u32 len = static_cast<u32>(in.size());
  const bool frag = (p.flags & TPP_LINK_PF_FRAG) != 0;
  TPP_FUZZ_CHECK((p.flags & ~static_cast<u32>(TPP_LINK_PF_FRAG | TPP_LINK_PF_ACKREQ)) ==
                 0);
  TPP_FUZZ_CHECK(p.channel == b[1] >> 4 && p.kind == (b[1] & 15u) && p.seq == b[2]);
  u32 pos = 3;
  if (frag) {
    TPP_FUZZ_CHECK(p.offset <= 65534u);
    pos += VarintSize(p.offset);
    if (p.offset == 0) {
      TPP_FUZZ_CHECK(p.total_len >= 1u && p.total_len <= 65535u);
      pos += VarintSize(p.total_len);
    } else {
      TPP_FUZZ_CHECK(p.total_len == 0 && p.body_len >= 1u);
    }
  } else {
    TPP_FUZZ_CHECK(p.offset == 0 && p.total_len == 0);
  }
  TPP_FUZZ_CHECK(p.body == b + pos &&
                 p.body_len ==
                     len - pos);  // the body lies inside the input and ends with it
  tpp_link_pkt q = p;
  Bytes out;
  std::int32_t rc =
      BuildExact([&](std::uint8_t* o, u32 cap,
                     u32* n) { return tpp_link_pkt_put_data(&q, nullptr, o, cap, n); },
                 len, &out);
  TPP_FUZZ_CHECK(rc == TPP_LINK_OK
                     ? out == in
                     : (rc == TPP_LINK_E_INVALID_ARGUMENT && Refusable(p, p.body_len)));
  tpp_link_msg_head h;  // the same packet with its message header taken apart
                        // (channels 1..15, whole or first fragment)
  if (p.channel == 0 || p.kind > TPP_LINK_KIND_CANCEL || (frag && p.offset != 0) ||
      tpp_link_pkt_head(p.kind, p.body, p.body_len, &h) != TPP_LINK_OK) {
    return;
  }
  q.body += h.size;
  q.body_len -= h.size;
  rc = BuildExact([&](std::uint8_t* o, u32 cap,
                      u32* n) { return tpp_link_pkt_put_data(&q, &h, o, cap, n); },
                  len, &out);
  TPP_FUZZ_CHECK(rc == TPP_LINK_OK
                     ? out == in
                     : (rc == TPP_LINK_E_INVALID_ARGUMENT && Refusable(p, q.body_len)));
}

/// Checks a parsed ACK against its bytes: flags, channel, status, sequence and the
/// progress fields.
void CheckAck(const Bytes& in, const tpp_link_pkt& p) {
  const std::uint8_t* b = in.data();
  const bool progress = (p.flags & TPP_LINK_PF_PROGRESS) != 0;
  TPP_FUZZ_CHECK((p.flags & ~static_cast<u32>(TPP_LINK_PF_PROGRESS)) == 0 &&
                 p.body == nullptr && p.body_len == 0);
  TPP_FUZZ_CHECK(p.channel == b[1] >> 4 && p.status == (b[1] & 15u) && p.seq == b[2]);
  u32 want = 3;
  if (progress) {
    TPP_FUZZ_CHECK(p.status == 0 && p.offset >= 1u && p.offset <= 65534u);
    want += VarintSize(p.offset);
  } else {
    TPP_FUZZ_CHECK(p.offset == 0);
  }
  TPP_FUZZ_CHECK(in.size() >= want);  // bytes after the defined end are ignored
  Bytes out;
  const std::int32_t rc =
      BuildExact([&](std::uint8_t* o, u32 cap,
                     u32* n) { return tpp_link_pkt_put_ack(&p, o, cap, n); },
                 want, &out);
  const bool reserved_status =
      p.status > MaxAckStatus();  // 8..15 parse; the builder writes 8 (AUTH) only with
                                  // security, never 9..15
  TPP_FUZZ_CHECK(reserved_status ? rc == TPP_LINK_E_INVALID_ARGUMENT
                                 : (rc == TPP_LINK_OK &&
                                    std::equal(out.begin(), out.end(), in.begin())));
}

/// Checks a parsed HELLO against its bytes: every field, and the versions it offers.
void CheckHello(const Bytes& in, const tpp_link_pkt& p) {
  const std::uint8_t* b = in.data();
  TPP_FUZZ_CHECK(in.size() >= 18u && p.flags == (b[0] & 1u) && p.body == nullptr);
  TPP_FUZZ_CHECK(p.versions == b[1] && p.my_nonce == Le(b + 2, 4) &&
                 p.echo_nonce == Le(b + 6, 4));
  TPP_FUZZ_CHECK(p.max_packet == Le(b + 10, 2) && p.max_message == Le(b + 12, 2) &&
                 p.frag_window == b[14]);
  TPP_FUZZ_CHECK(p.capabilities == b[15] && p.names_count == Le(b + 16, 2));
  const u32 hi = p.versions >> 4;
  const u32 lo = p.versions & 15u;  // section 3.4 ranges
  TPP_FUZZ_CHECK(lo >= 1u && lo <= hi && p.my_nonce != 0 && p.max_packet >= 20u &&
                 p.max_message >= 1u);
  TPP_FUZZ_CHECK(p.frag_window >= 1u && p.names_count <= TPP_LINK_MAX_NAMES);
  Bytes want(b, b + 18);  // the builder sends flag bits 3..1 as 0, and the capability
                          // bits outside HelloCapabilityMask as 0
  want[0] = static_cast<std::uint8_t>(want[0] & 1u);
  want[15] = static_cast<std::uint8_t>(want[15] & HelloCapabilityMask());
  Bytes out;
  TPP_FUZZ_CHECK(BuildExact([&](std::uint8_t* o, u32 cap,
                                u32* n) { return tpp_link_pkt_put_hello(&p, o, cap, n); },
                            18, &out) == TPP_LINK_OK);
  TPP_FUZZ_CHECK(out == want);
}

}  // namespace

/// Parses in and checks that the result keeps every rule of the packet.
void CheckParse(const Bytes& in) {
  tpp_link_pkt p;
  std::memset(&p, 0xA5, sizeof p);
  TPP_FUZZ_CHECK(tpp_link_pkt_parse(nullptr, 5, &p) == TPP_LINK_E_INVALID_ARGUMENT);
  TPP_FUZZ_CHECK(tpp_link_pkt_parse(in.data(), static_cast<u32>(in.size()), nullptr) ==
                 TPP_LINK_E_INVALID_ARGUMENT);
  const std::int32_t rc = tpp_link_pkt_parse(in.data(), static_cast<u32>(in.size()), &p);
  if (rc != TPP_LINK_OK) {
    TPP_FUZZ_CHECK(rc == TPP_LINK_E_INVALID_ARGUMENT && KnownDrop(p.drop));
    return;
  }
  TPP_FUZZ_CHECK(p.drop == 0 && (in[0] & 0xC0u) == 0 && p.type == ((in[0] >> 4) & 3u));
  if (p.type == TPP_LINK_PT_DATA) {
    CheckData(in, p);
  } else if (p.type == TPP_LINK_PT_ACK) {
    CheckAck(in, p);
  } else {
    TPP_FUZZ_CHECK(p.type == TPP_LINK_PT_HELLO);
    CheckHello(in, p);
  }
}

}  // namespace tpp_fuzz
