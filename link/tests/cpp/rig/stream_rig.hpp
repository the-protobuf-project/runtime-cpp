// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/rig/stream_rig.hpp The rig of the tests of streaming calls: the
 * three methods, an open pair, and helpers that move time until something happens.
 * @ingroup link_tests */
#ifndef TPP_TESTS_CPP_STREAM_RIG_HPP_
#define TPP_TESTS_CPP_STREAM_RIG_HPP_

#include <functional>

#include "link/tests/support/features.h"
#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {

/// A method with a request stream of numbers and one number as the reply: a sum.
inline constexpr RequestStreamMethod<Interval, Interval> kSum{.id = 32, .channel = 1};
/// A method with one request (how many) and a reply stream of numbers.
inline constexpr ReplyStreamMethod<Interval, Interval> kCount{.id = 33, .channel = 2};
/// A method with both streams: every number comes back doubled.
inline constexpr BothStreamsMethod<Interval, Interval> kEcho{.id = 34, .channel = 3};

/// What an end saw of the events that streaming adds.
struct Events {
  std::vector<Event> all;  ///< Every event.
  /// How many events of this code.
  int Count(Ev c) const {
    int n = 0;
    for (const Event& e : all) {
      n += e.code == c ? 1 : 0;
    }
    return n;
  }
};

/// Moves the clock a millisecond at a time until done() or ms have passed; true when
/// done() holds.
inline bool RunUntil(Pair<>& p, const std::function<bool()>& done,
                     std::uint32_t ms = 3000) {
  for (std::uint32_t i = 0; i < ms && !done(); ++i) {
    p.Run(1);
  }
  return done();
}

/// The numbers 1..n in a vector.
inline std::vector<std::uint32_t> Upto(std::uint32_t n) {
  std::vector<std::uint32_t> v(n);
  for (std::uint32_t i = 0; i < n; ++i) {
    v[i] = i + 1;
  }
  return v;
}

}  // namespace tpp_test

#endif  // TPP_TESTS_CPP_STREAM_RIG_HPP_
