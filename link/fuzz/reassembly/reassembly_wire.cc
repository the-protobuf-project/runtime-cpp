// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/fuzz/reassembly/reassembly_wire.cc The wire side of the reassembly fuzz target (see reassembly_wire.h). @ingroup link_fuzz */
#include "link/fuzz/reassembly/reassembly_wire.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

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

/// The CRC-32 of bytes, going on from crc.
u32 Crc32(const Bytes& bytes, u32 crc) {
  crc = ~crc;
  for (const std::uint8_t b : bytes) {
    crc ^= b;
    for (int i = 0; i < 8; ++i) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return ~crc;
}

/// The COBS encoding of d.
Bytes CobsEncode(const Bytes& d) {
  Bytes out;
  std::size_t i = 0;
  for (;;) {
    std::size_t run = 0;
    while (i + run < d.size() && d[i + run] != 0 && run < 254) {
      ++run;
    }
    out.push_back(U8(static_cast<u32>(run) + 1u));
    out.insert(out.end(), d.begin() + static_cast<std::ptrdiff_t>(i), d.begin() + static_cast<std::ptrdiff_t>(i + run));
    i += run;
    if (run == 254) {
      if (i == d.size()) {
        break;
      }
      continue;
    }
    if (i < d.size()) {  // a zero follows: consumed, and the next block is written even when it is the last byte
      ++i;
      continue;
    }
    break;
  }
  return out;
}

/// Decodes the COBS frame f into content; false when it is not valid.
bool CobsDecode(const Bytes& f, Bytes* content) {
  content->clear();
  for (std::size_t pos = 0; pos < f.size();) {
    const std::size_t code = f[pos++];
    if (code == 0 || f.size() - pos < code - 1) {
      return false;
    }
    if (std::find(f.begin() + static_cast<std::ptrdiff_t>(pos), f.begin() + static_cast<std::ptrdiff_t>(pos + code - 1), 0) !=
        f.begin() + static_cast<std::ptrdiff_t>(pos + code - 1)) {
      return false;  // a 00 data byte inside a block
    }
    content->insert(content->end(), f.begin() + static_cast<std::ptrdiff_t>(pos), f.begin() + static_cast<std::ptrdiff_t>(pos + code - 1));
    pos += code - 1;
    if (code < 255 && pos < f.size()) {
      content->push_back(0);
    }
  }
  return true;
}

/// Appends the varint of v to out; mode 1 and 2 write it with one and three more bytes (an overlong form).
void PutVarint(Bytes* out, u32 v, int mode) {
  Bytes t;
  do {
    t.push_back(U8(v & 0x7Fu) | (v > 0x7Fu ? 0x80u : 0u));
    v >>= 7;
  } while (v != 0);
  if (mode != 0) {
    t.back() = U8(t.back() | 0x80u);
  }
  if (mode == 1) {
    t.push_back(0);
  }
  if (mode == 2) {
    t.insert(t.end(), {0x80, 0x80, 0x00});
  }
  out->insert(out->end(), t.begin(), t.end());
}

/// The length of the varint of v.
u32 VarintLen(u32 v) {
  Bytes t;
  PutVarint(&t, v);
  return static_cast<u32>(t.size());
}

/// The byte at pos of a message, from its channel, ack and seq.
std::uint8_t Pattern(unsigned channel, unsigned ack, unsigned seq, unsigned pos) {
  return U8(0x41u + seq * 37u + pos * 11u + channel * 5u + ack * 3u);
}

/// Prints what and the bytes when TPP_FUZZ_TRACE is set.
void Trace(const char* what, const std::uint8_t* data, std::size_t size) {
  static const bool on = std::getenv("TPP_FUZZ_TRACE") != nullptr;
  if (on) {
    std::fprintf(stderr, "%-8s %s\n", what, ToHex(data, size).c_str());
  }
}

/// The DATA packet of s.
Bytes BuildData(const DataSpec& s) {
  Bytes b = {U8(0x10u | s.frag | (s.ack << 1) | s.control_extra), U8((s.channel << 4) | (s.kind & 15u)), U8(s.seq)};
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
Bytes BuildAck(unsigned channel, unsigned status, unsigned seq, bool progress, u32 offset, int varint_mode) {
  Bytes b = {U8(0x20u | (progress ? 1u : 0u)), U8((channel << 4) | (status & 15u)), U8(seq)};
  if (progress) {
    PutVarint(&b, offset, varint_mode);
  }
  return b;
}

/// A HELLO packet with these nonces and limits.
Bytes BuildHello(bool echoed, u32 nonce, u32 echo, u32 max_message, unsigned frag_window, bool reliable) {
  Bytes b = {echoed ? std::uint8_t{1} : std::uint8_t{0}, 0x11};
  for (const u32 v : {nonce, echo}) {
    b.insert(b.end(), {U8(v), U8(v >> 8), U8(v >> 16), U8(v >> 24)});
  }
  b.insert(b.end(), {0xF4, 0x00, U8(max_message), U8(max_message >> 8), U8(frag_window), reliable ? std::uint8_t{1} : std::uint8_t{0}, 3, 0});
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
  return GetVarint(p, &pos, 3, &o->offset) && o->offset <= 65534 && (o->offset != 0 || (GetVarint(p, &pos, 3, &total) && total >= 1));
}

}  // namespace tpp_fuzz
