// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

#pragma once
/** @file link/tests/service/wire.hpp wire.hpp: the protobuf wire format, the little the
 * example needs (a nested message is at most 127 bytes): the output and input sides, and
 * zigzag. payload.hpp writes the codecs over it. @ingroup link_tests */
#include <cstddef>
#include <cstdint>
#include <span>

namespace wire {  // the protobuf wire format
/// The output side of the wire format: the buffer, what was written, and whether it all
/// fit.
struct Out {
  std::span<std::byte> b;  ///< The buffer.
  std::size_t n = 0;       ///< Bytes written.
  bool ok = true;          ///< False once a byte did not fit.
  /// One byte.
  void put(unsigned v) {
    if (n < b.size()) {
      b[n++] = std::byte(v);
    } else {
      ok = false;
    }
  }
  /// A varint.
  void varint(std::uint64_t v) {
    for (; v >= 0x80; v >>= 7) {
      put(unsigned(v | 0x80));
    }
    put(unsigned(v));
  }
  /// A field of wire type 0: its tag and a varint.
  void field(unsigned num, std::uint64_t v) {
    put(num << 3);
    varint(v);
  }
  /// A field of wire type 2 that holds a message of at most 127 bytes.
  template <class M> void message(unsigned num, const M& m) {
    put(num << 3 | 2);
    const std::size_t at = n;
    put(0);
    enc(*this, m);
    if (ok) {
      b[at] = std::byte(n - at - 1);
    }
  }
};
/// The input side of the wire format: the bytes left and whether they were all well
/// formed.
struct In {
  std::span<const std::byte> b;  ///< The bytes left.
  bool ok = true;                ///< False once something did not parse.
  /// A varint: at most ten bytes.
  std::uint64_t varint() {
    for (std::uint64_t v = 0, s = 0; !b.empty() && s < 70; s += 7) {
      const unsigned c = unsigned(b[0]);
      b = b.subspan(1);
      v |= std::uint64_t(c & 0x7f) << s;
      if (!(c & 0x80)) {
        return v;
      }
    }
    ok = false;
    return 0;
  }
  /// The number of the next field and its wire type in type; 0 at the end or after an
  /// error.
  unsigned next(unsigned& type) {
    if (b.empty() || !ok) {
      return 0;
    }
    const auto k = varint();
    type = unsigned(k & 7);
    return unsigned(k >> 3);
  }
  /// A length-delimited field: its bytes.
  std::span<const std::byte> bytes() {
    const auto n = varint();
    if (n > b.size()) {
      ok = false;
      return {};
    }
    const auto r = b.first(n);
    b = b.subspan(n);
    return r;
  }
  /// A nested message.
  template <class M> void message(M& m) {
    In in{bytes()};
    dec(in, m);
    ok = ok && in.ok;
  }
  /// Skips a field of wire type 0 or 2.
  void skip(unsigned type) {
    if (type == 0) {
      varint();
    } else if (type == 2) {
      bytes();
    } else {
      ok = false;
    }
  }
};
/// Zigzag of a sint32.
inline std::uint64_t zig(std::int32_t v) {
  return std::uint32_t(v) << 1 ^ std::uint32_t(v >> 31);
}
/// The inverse of zig.
inline std::int32_t unzig(std::uint64_t v) {
  return std::int32_t(v >> 1) ^ -std::int32_t(v & 1);
}
}  // namespace wire
