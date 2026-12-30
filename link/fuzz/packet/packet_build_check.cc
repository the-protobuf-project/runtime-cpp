// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/packet/packet_build_check.cc CheckBuild: the builders on arbitrary
 * fields. Whatever they accept, the parser reads back; whatever the capacity, they stay
 * in it. @ingroup link_fuzz */
#include <cstring>

#include "link/fuzz/packet/packet_check.h"
#include "tpp/link/core/limits.h"
#include "tpp/link/core/packet/packet.h"

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

/** Reads the input as a stream of fields; past the end it reads 0. Most reads are cut to
 * a range, 1 in 16 are not. */
class Fields {
 public:
  explicit Fields(const Bytes& in) : in_(in) {}
  u32 Raw(int bytes) {
    u32 v = 0;
    for (int i = 0; i < bytes; ++i) {
      v |= static_cast<u32>(pos_ < in_.size() ? in_[pos_++] : 0) << (8 * i);
    }
    return v;
  }
  u32 Ranged(int bytes, u32 mask) {
    return (Raw(1) & 15u) == 0 ? Raw(bytes) : (Raw(bytes) & mask);
  }
  const std::uint8_t* Take(u32 n) {
    const std::uint8_t* p = pos_ + n <= in_.size() ? in_.data() + pos_ : nullptr;
    pos_ = pos_ + n <= in_.size() ? pos_ + n : in_.size();
    return p;
  }

 private:
  const Bytes& in_;
  std::size_t pos_ = 0;
};

/** Builds with the exact size, and with one byte less (BUFFER_TOO_SMALL, *len the size
 * needed); returns the first result. */
template <class Build> std::int32_t Built(Build build, Bytes* out) {
  Bytes big(256);  // an upper bound of every packet built here: 3 + 5 + 9 bytes of
                   // header, at most 39 of payload
  u32 n = 0;
  const std::int32_t rc = build(big.data(), static_cast<u32>(big.size()), &n);
  TPP_FUZZ_CHECK(rc == TPP_LINK_OK || rc == TPP_LINK_E_INVALID_ARGUMENT);
  if (rc != TPP_LINK_OK) {
    return rc;
  }
  const Bytes exact(big.begin(), big.begin() + n);
  Bytes sized(n);
  u32 m = 0;
  TPP_FUZZ_CHECK(build(sized.data(), n, &m) == TPP_LINK_OK && m == n && sized == exact);
  Bytes small(n - 1);
  TPP_FUZZ_CHECK(build(small.data(), n - 1, &m) == TPP_LINK_E_BUFFER_TOO_SMALL && m == n);
  *out = exact;
  return rc;
}

/// Builds a HELLO from the fuzz input, decodes what was built, and checks that every
/// field came back.
void BuildHello(Fields& f) {
  tpp_link_pkt p = {};
  p.flags = static_cast<std::uint8_t>(f.Raw(1) & 1u);
  p.versions = static_cast<std::uint8_t>(f.Raw(1));
  p.my_nonce = f.Ranged(4, 0xFFFFFFFFu);
  p.echo_nonce = f.Raw(4);
  p.max_packet = static_cast<std::uint16_t>(f.Ranged(2, 0x03FFu));
  p.max_message = static_cast<std::uint16_t>(f.Ranged(2, 0x0FFFu));
  p.frag_window = static_cast<std::uint8_t>(f.Raw(1) & 15u);
  p.capabilities = static_cast<std::uint8_t>(f.Raw(1));
  p.names_count = static_cast<std::uint16_t>((f.Raw(1) & 7u) == 0
                                                 ? 12255u + (f.Raw(1) & 3u)
                                                 : f.Ranged(2, 0x3FFFu));  // the edge too
  Bytes out;
  const std::int32_t rc =
      Built([&](std::uint8_t* o, u32 cap,
                u32* n) { return tpp_link_pkt_put_hello(&p, o, cap, n); },
            &out);
  const u32 lo = p.versions & 15u;  // the ranges of section 3.4, written again here
  const bool valid = lo >= 1u && lo <= (p.versions >> 4) && p.my_nonce != 0 &&
                     p.max_packet >= 20u && p.max_message >= 1u && p.frag_window >= 1u &&
                     p.names_count <= 12256u;
  TPP_FUZZ_CHECK((rc == TPP_LINK_OK) == valid);
  if (rc != TPP_LINK_OK) {
    return;
  }
  tpp_link_pkt q;
  TPP_FUZZ_CHECK(out.size() == 18u &&
                 tpp_link_pkt_parse(out.data(), 18, &q) == TPP_LINK_OK &&
                 q.type == TPP_LINK_PT_HELLO);
  TPP_FUZZ_CHECK(q.flags == p.flags && q.versions == p.versions &&
                 q.my_nonce == p.my_nonce && q.echo_nonce == p.echo_nonce);
  TPP_FUZZ_CHECK(q.max_packet == p.max_packet && q.max_message == p.max_message &&
                 q.frag_window == p.frag_window);
  TPP_FUZZ_CHECK(q.capabilities == (p.capabilities & HelloCapabilityMask()) &&
                 q.names_count == p.names_count);
}

/// Builds an ACK from the fuzz input, decodes it, and checks that every field came back.
void BuildAck(Fields& f) {
  tpp_link_pkt p = {};
  p.flags = static_cast<std::uint8_t>(f.Raw(1) & 1u);
  p.channel = static_cast<std::uint8_t>(f.Ranged(1, 15u));
  p.status = static_cast<std::uint8_t>(
      f.Ranged(1, 15u));  // 8 is built only with security, 9 to 15 never
  p.seq = static_cast<std::uint8_t>(f.Raw(1));
  p.offset = f.Ranged(3, 0xFFFFu);
  Bytes out;
  const std::int32_t rc =
      Built([&](std::uint8_t* o, u32 cap,
                u32* n) { return tpp_link_pkt_put_ack(&p, o, cap, n); },
            &out);
  const bool progress = (p.flags & TPP_LINK_PF_PROGRESS) != 0;
  const bool valid =
      p.channel <= 15u && p.status <= MaxAckStatus() &&
      (!progress || (p.status == 0 && p.offset >= 1u && p.offset <= 65534u));
  TPP_FUZZ_CHECK((rc == TPP_LINK_OK) == valid);
  if (rc != TPP_LINK_OK) {
    return;
  }
  tpp_link_pkt q;
  TPP_FUZZ_CHECK(tpp_link_pkt_parse(out.data(), static_cast<u32>(out.size()), &q) ==
                     TPP_LINK_OK &&
                 q.type == TPP_LINK_PT_ACK);
  TPP_FUZZ_CHECK(q.flags == p.flags && q.channel == p.channel && q.status == p.status &&
                 q.seq == p.seq);
  TPP_FUZZ_CHECK(q.offset == ((p.flags & TPP_LINK_PF_PROGRESS) != 0 ? p.offset : 0));
}

/// Builds a DATA packet with a message head from the fuzz input, decodes it, and checks
/// the fields and the payload.
void BuildData(Fields& f) {
  tpp_link_pkt p = {};
  tpp_link_msg_head h = {};
  p.flags = static_cast<std::uint8_t>(f.Raw(1) & 3u);
  p.channel = static_cast<std::uint8_t>(f.Ranged(1, 15u));
  p.kind = static_cast<std::uint8_t>(f.Ranged(1, 3u));
  p.seq = static_cast<std::uint8_t>(f.Raw(1));
  p.offset = (f.Raw(1) & 3u) == 0 ? f.Ranged(3, 0xFFFFu) : 0;
  p.total_len = f.Ranged(3, 0xFFFFu);
  p.body_len = f.Raw(1) % 40u;
  p.body = f.Take(p.body_len);
  const bool with_head = (f.Raw(1) & 1u) != 0;
  h.kind = with_head ? static_cast<std::uint8_t>(f.Raw(1) & 3u) : p.kind;
  h.id = static_cast<std::uint16_t>(f.Ranged(2, 0x3FFFu));
  h.call_id = static_cast<std::uint16_t>(f.Ranged(2, 0xFFFFu));
  h.deadline_ms = f.Ranged(3, 0x1FFFFFu);
  h.status = static_cast<std::uint8_t>(f.Raw(1));
  if (p.body == nullptr) {
    p.body_len = 0;
  }
  Bytes out;
  const tpp_link_msg_head* hp = with_head ? &h : nullptr;
  if (Built([&](std::uint8_t* o, u32 cap,
                u32* n) { return tpp_link_pkt_put_data(&p, hp, o, cap, n); },
            &out) != TPP_LINK_OK) {
    return;
  }
  tpp_link_pkt q;
  TPP_FUZZ_CHECK(tpp_link_pkt_parse(out.data(), static_cast<u32>(out.size()), &q) ==
                     TPP_LINK_OK &&
                 q.type == TPP_LINK_PT_DATA);
  const bool frag = (p.flags & TPP_LINK_PF_FRAG) != 0;
  TPP_FUZZ_CHECK(q.flags == p.flags && q.channel == p.channel && q.kind == p.kind &&
                 q.seq == p.seq);
  TPP_FUZZ_CHECK(q.offset == (frag ? p.offset : 0) &&
                 q.total_len == (frag && p.offset == 0 ? p.total_len : 0));
  TPP_FUZZ_CHECK(q.body_len >= p.body_len &&
                 (p.body_len == 0 || std::memcmp(q.body + q.body_len - p.body_len, p.body,
                                                 p.body_len) == 0));
  if (!with_head || (h.kind == TPP_LINK_KIND_CANCEL && p.body_len != 0)) {
    return;  // the builder leaves "a CANCEL has no payload" to the caller
  }
  tpp_link_msg_head r;
  TPP_FUZZ_CHECK(tpp_link_pkt_head(h.kind, q.body, q.body_len, &r) == TPP_LINK_OK &&
                 r.size == q.body_len - p.body_len);
  const bool has_id = h.kind <= TPP_LINK_KIND_REQUEST;
  TPP_FUZZ_CHECK(r.id == (has_id ? h.id : 0) &&
                 r.call_id == (h.kind != TPP_LINK_KIND_PUBLISH ? h.call_id : 0));
  TPP_FUZZ_CHECK(r.deadline_ms == (h.kind == TPP_LINK_KIND_REQUEST ? h.deadline_ms : 0));
  TPP_FUZZ_CHECK(r.status == (h.kind == TPP_LINK_KIND_REPLY ? h.status : 0));
}

}  // namespace

/// Builds a HELLO, an ACK or a DATA from the fields of in and checks it.
void CheckBuild(const Bytes& in) {
  Fields f(in);
  const u32 which = f.Raw(1) % 3u;
  if (which == 0) {
    BuildHello(f);
  } else if (which == 1) {
    BuildAck(f);
  } else {
    BuildData(f);
  }
}

}  // namespace tpp_fuzz
