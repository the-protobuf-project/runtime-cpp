// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_wire.cc The wire side of the reassembly fuzz
 * target (see reassembly_wire.h): CRC-32, COBS, varints, the pattern and the trace; the
 * packets are built and read in reassembly_packets.cc. @ingroup link_fuzz */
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
    out.insert(out.end(), d.begin() + static_cast<std::ptrdiff_t>(i),
               d.begin() + static_cast<std::ptrdiff_t>(i + run));
    i += run;
    if (run == 254) {
      if (i == d.size()) {
        break;
      }
      continue;
    }
    if (i < d.size()) {  // a zero follows: consumed, and the next block is written even
                         // when it is the last byte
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
    if (std::find(f.begin() + static_cast<std::ptrdiff_t>(pos),
                  f.begin() + static_cast<std::ptrdiff_t>(pos + code - 1),
                  0) != f.begin() + static_cast<std::ptrdiff_t>(pos + code - 1)) {
      return false;  // a 00 data byte inside a block
    }
    content->insert(content->end(), f.begin() + static_cast<std::ptrdiff_t>(pos),
                    f.begin() + static_cast<std::ptrdiff_t>(pos + code - 1));
    pos += code - 1;
    if (code < 255 && pos < f.size()) {
      content->push_back(0);
    }
  }
  return true;
}

/// Appends the varint of v to out; mode 1 and 2 write it with one and three more bytes
/// (an overlong form).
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

}  // namespace tpp_fuzz
