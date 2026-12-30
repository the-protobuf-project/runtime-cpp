// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_packets.cc The packets of the reassembly fuzz
 * target (see reassembly_wire.h): the DATA, ACK and HELLO that the scripted peer sends,
 * and the reader of the packets that the link sends. @ingroup link_fuzz */
#include "link/fuzz/reassembly/reassembly_wire.h"

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

/// The low byte of v.
std::uint8_t U8(u32 v) {
  return static_cast<std::uint8_t>(v & 0xFFu);
}

/// Appends 16 bits, little-endian.
void PutU16(Bytes* out, u32 v) {
  out->push_back(U8(v));
  out->push_back(U8(v >> 8));
}

/** Reads a varint of at most max bytes: false when cut off, not minimal or too long. */
bool GetVarint(const Bytes& in, std::size_t* pos, u32 max, u32* value) {
  u32 v = 0, n = 0;
  for (; *pos + n < in.size() && n < max; ++n) {
    const u32 b = in[*pos + n];
    v |= (b & 0x7Fu) << (7 * n);
    if ((b & 0x80u) == 0) {
      if (n > 0 && b == 0) {
        return false;  // not minimal
      }
      *pos += n + 1;
      *value = v;
      return true;
    }
  }
  return false;
}

}  // namespace

/// The DATA packet of s.
Bytes BuildData(const DataSpec& s) {
  Bytes b = {U8(0x10u | s.frag | (s.ack << 1) | s.control_extra),
             U8((s.channel << 4) | (s.kind & 15u)), U8(s.seq)};
  const bool first = s.frag == 0 || s.offset == 0;
  if (s.frag != 0) {
    PutVarint(&b, s.offset, s.varint_mode);
    if (s.offset == 0) {
      PutVarint(&b, s.total, s.varint_mode);
    }
  }
  if (first && s.header && s.channel != 0) {
    if (s.kind <= 1) {
      PutVarint(&b, s.id);
    }
    if (s.kind >= 1 && s.kind <= 3) {
      PutU16(&b, s.call_id);
    }
    if (s.kind == 1) {
      PutVarint(&b, s.deadline);
    }
    if (s.kind == 2) {
      b.push_back(U8(s.status));
    }
  }
  if (!s.body.empty()) {
    b.insert(b.end(), s.body.begin(), s.body.end());
  } else {
    for (unsigned i = 0; i < s.n; ++i) {
      b.push_back(Pattern(s.channel, s.ack, s.seq, (s.frag != 0 ? s.offset : 0u) + i));
    }
  }
  return b;
}

/// An ACK packet: final, or progress with offset.
Bytes BuildAck(unsigned channel, unsigned status, unsigned seq, bool progress, u32 offset,
               int varint_mode) {
  Bytes b = {U8(0x20u | (progress ? 1u : 0u)), U8((channel << 4) | (status & 15u)),
             U8(seq)};
  if (progress) {
    PutVarint(&b, offset, varint_mode);
  }
  return b;
}

/// A HELLO packet with these nonces and limits.
Bytes BuildHello(bool echoed, u32 nonce, u32 echo, u32 max_message, unsigned frag_window,
                 bool reliable) {
  Bytes b = {echoed ? std::uint8_t{1} : std::uint8_t{0}, 0x11};
  for (const u32 v : {nonce, echo}) {
    b.insert(b.end(), {U8(v), U8(v >> 8), U8(v >> 16), U8(v >> 24)});
  }
  b.insert(b.end(), {0xF4, 0x00, U8(max_message), U8(max_message >> 8), U8(frag_window),
                     reliable ? std::uint8_t{1} : std::uint8_t{0}, 3, 0});
  return b;
}

/// Parses a packet that the link sent into o; false when it breaks a rule.
bool ParseOut(const Bytes& p, Out* o) {
  *o = Out();
  if (p.empty() || (p[0] & 0xC0u) != 0 || ((p[0] >> 4) & 3u) == 3u) {
    return false;
  }
  const unsigned type = (p[0] >> 4) & 3u;
  if (type == 0) {
    o->type = 0;
    if (p.size() < 18) {
      return false;
    }
    o->nonce = u32{p[2]} | u32{p[3]} << 8 | u32{p[4]} << 16 | u32{p[5]} << 24;
    return o->nonce != 0;
  }
  if (p.size() < 3 || (p[0] & (type == 1 ? 0x0Cu : 0x0Eu)) != 0) {
    return false;
  }
  o->channel = p[1] >> 4;
  o->seq = p[2];
  std::size_t pos = 3;
  if (type == 2) {
    o->type = 2;
    o->progress = p[0] & 1u;
    o->status = p[1] & 15u;
    if (o->progress != 0 && (o->status != 0 || !GetVarint(p, &pos, 3, &o->offset))) {
      return false;
    }
    return o->progress == 0 || (o->offset >= 1 && o->offset <= 65534);
  }
  o->type = 1;
  o->kind = p[1] & 15u;
  o->frag = p[0] & 1u;
  o->ack = (p[0] >> 1) & 1u;
  if (o->frag == 0) {
    return true;
  }
  u32 total = 0;
  return GetVarint(p, &pos, 3, &o->offset) && o->offset <= 65534 &&
         (o->offset != 0 || (GetVarint(p, &pos, 3, &total) && total >= 1));
}

}  // namespace tpp_fuzz
