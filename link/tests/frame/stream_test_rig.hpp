// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/frame/stream_test_rig.hpp The rig of stream_test.cc: its constants,
 * types and helpers, apart from its tests. @ingroup link_tests */
#ifndef LINK_TESTS_FRAME_STREAM_TEST_RIG_HPP_
#define LINK_TESTS_FRAME_STREAM_TEST_RIG_HPP_

#include <cstdint>
#include <vector>
#include "gtest/gtest.h"
#include "link/tests/frame/hex.h"
#include "tpp/link/frame/cobs.h"

using tpp_test::Bytes;    ///< Short for tpp_test::Bytes.
using tpp_test::Guarded;  ///< Short for tpp_test::Guarded.
using tpp_test::Hex;      ///< Short for tpp_test::Hex.
using tpp_test::Rng;      ///< Short for tpp_test::Rng.

/// What one push gave: the result, and the frame when it is FRAME.
struct Event {
  std::uint32_t result;  ///< TPP_LINK_STREAM_*
  Bytes frame;           ///< for FRAME: the bytes in the buffer
  /// Equal when the result and the frame are.
  bool operator==(const Event& o) const {
    return result == o.result && frame == o.frame;
  }
};

/// Pushes every byte; collects what is not MORE.
class Splitter {
 public:
  /// A decoder for frames of at most fmax bytes.
  explicit Splitter(std::uint32_t fmax) : fmax_(fmax), buf_(fmax) {
    std::memset(&d_, 0, sizeof d_);
  }
  /// Pushes each byte; what each push that is not MORE gave.
  std::vector<Event> Feed(const Bytes& bytes) {
    std::vector<Event> out;
    for (std::uint8_t b : bytes) {
      std::uint32_t r = 99;
      EXPECT_EQ(tpp_link_cobs_stream_push(&d_, buf_.data(), fmax_, b, &r), TPP_LINK_OK);
      if (r == TPP_LINK_STREAM_MORE) {
        continue;
      }
      Event e{r, Bytes()};
      if (r == TPP_LINK_STREAM_FRAME) {
        e.frame = Bytes(buf_.data(), buf_.data() + d_.frame_len);
      }
      out.push_back(e);
    }
    return out;
  }
  /// The decoder.
  const tpp_link_decoder& decoder() const {
    return d_;
  }

 private:
  std::uint32_t fmax_;  ///< The largest frame.
  Guarded buf_;         ///< The frame buffer, guarded.
  tpp_link_decoder d_;  ///< The decoder.
};

/// The event of a whole frame with these bytes.
inline Event Frame(const char* hex) {
  return Event{TPP_LINK_STREAM_FRAME, Hex(hex)};
}
/// An event of kind r with no bytes.
inline Event Kind(std::uint32_t r) {
  return Event{r, Bytes()};
}

#endif  // LINK_TESTS_FRAME_STREAM_TEST_RIG_HPP_
