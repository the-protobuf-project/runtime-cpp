// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/rig/call_cancel_rig.hpp The helpers of call_cancel_test.cc: the
 * method of its calls and the record of what the test saw. @ingroup link_tests */
#ifndef TPP_LINK_TESTS_CPP_RIG_CALL_CANCEL_RIG_HPP_
#define TPP_LINK_TESTS_CPP_RIG_CALL_CANCEL_RIG_HPP_

#include <utility>

#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {

/// The method of the calls.
constexpr Method<Interval, Interval> kSet{.id = 33, .channel = 2};

/// What the test saw.
struct Seen {
  std::vector<Outcome<Interval>> outcomes;  ///< Every end of a call.
  std::vector<Event> events;                ///< Every event.
  std::vector<Reply<Interval>> kept;        ///< Replies the handler kept for later.
};

/// Records an end of a call.
struct Hooks {
  Seen* s;  ///< The record.
  /// Records an end of a call.
  void operator()(const Outcome<Interval>& o) const {
    s->outcomes.push_back(o);
  }
};

}  // namespace tpp_test

#endif  // TPP_LINK_TESTS_CPP_RIG_CALL_CANCEL_RIG_HPP_
