// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/frame/hex.h Helpers of the frame and packet tests: bytes from hex
 * text, a seeded generator, a buffer with guard bytes. @ingroup link_tests */
#ifndef TPP_TESTS_FRAME_HEX_H_
#define TPP_TESTS_FRAME_HEX_H_

#include <cstdint>
#include <cstring>
#include <vector>

namespace tpp_test {

/// A byte string.
using Bytes = std::vector<std::uint8_t>;

/// "10 10 07 20" -> {0x10, 0x10, 0x07, 0x20}. Anything but a hex digit separates bytes.
inline Bytes Hex(const char* text) {
  Bytes out;
  int high = -1;
  for (const char* p = text; *p != 0; ++p) {
    int v = -1;
    if (*p >= '0' && *p <= '9') {
      v = *p - '0';
    }
    if (*p >= 'a' && *p <= 'f') {
      v = *p - 'a' + 10;
    }
    if (*p >= 'A' && *p <= 'F') {
      v = *p - 'A' + 10;
    }
    if (v < 0) {
      high = -1;
    } else if (high < 0) {
      high = v;
    } else {
      out.push_back(static_cast<std::uint8_t>(high * 16 + v));
      high = -1;
    }
  }
  return out;
}

/// n bytes first, first + 1, ... (wrapping at 256).
inline Bytes Counting(std::size_t n, std::uint8_t first) {
  Bytes out(n);
  for (std::size_t i = 0; i < n; ++i) {
    out[i] = static_cast<std::uint8_t>(first + i);
  }
  return out;
}

/// a followed by b.
inline Bytes Cat(Bytes a, const Bytes& b) {
  a.insert(a.end(), b.begin(), b.end());
  return a;
}

/// xorshift32: the same sequence on every host, so a failing seed can be replayed.
class Rng {
 public:
  /// Starts the sequence at seed (0 is replaced by 1).
  explicit Rng(std::uint32_t seed) : s_(seed != 0 ? seed : 1u) {}
  /// The next 32-bit value.
  std::uint32_t Next() {
    s_ ^= s_ << 13;
    s_ ^= s_ >> 17;
    s_ ^= s_ << 5;
    return s_;
  }
  /// A value below n (n above 0).
  std::uint32_t Below(std::uint32_t n) {
    return Next() % n;
  }  // n > 0
  /// The next byte.
  std::uint8_t Byte() {
    return static_cast<std::uint8_t>(Next() >> 11);
  }
  /// Bytes with about one in 'zero_in' being zero (0: never zero).
  Bytes Fill(std::size_t n, std::uint32_t zero_in) {
    Bytes out(n);
    for (auto& b : out) {
      b = Byte();
      if (zero_in != 0 && Below(zero_in) == 0) {
        b = 0;
      }
      if (zero_in == 0 && b == 0) {
        b = 1;
      }
    }
    return out;
  }

 private:
  /// The generator state.
  std::uint32_t s_;
};

/// A buffer of cap bytes between guard bytes: Intact() is false when something wrote
/// outside it.
class Guarded {
 public:
  /// Makes the buffer of cap bytes and its guards.
  explicit Guarded(std::size_t cap) : buf_(cap + 2 * kGuard, 0xA5), cap_(cap) {}
  /// The first byte of the buffer proper.
  std::uint8_t* data() {
    return buf_.data() + kGuard;
  }
  /// The size of the buffer proper.
  std::size_t cap() const {
    return cap_;
  }
  /// The first n bytes of the buffer proper.
  Bytes Contents(std::size_t n) const {
    return Bytes(buf_.begin() + kGuard,
                 buf_.begin() + kGuard + static_cast<std::ptrdiff_t>(n));
  }
  /// False when something wrote outside the buffer.
  bool Intact() const {
    for (std::size_t i = 0; i < kGuard; ++i) {
      if (buf_[i] != 0xA5 || buf_[kGuard + cap_ + i] != 0xA5) {
        return false;
      }
    }
    return true;
  }

 private:
  /// Bytes of guard on each side.
  static constexpr std::size_t kGuard = 8;
  /// The guards and the buffer.
  Bytes buf_;
  /// The size of the buffer proper.
  std::size_t cap_;
};

}  // namespace tpp_test

#endif  // TPP_TESTS_FRAME_HEX_H_
