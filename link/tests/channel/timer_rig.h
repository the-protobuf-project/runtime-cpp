// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/channel/timer_rig.h The helpers of timer_test.cc: a payload of 20
 * bytes, two fragments at 20-byte packets. @ingroup link_tests */
#ifndef TPP_LINK_TESTS_CHANNEL_TIMER_RIG_H_
#define TPP_LINK_TESTS_CHANNEL_TIMER_RIG_H_

#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/channel/fake_messages.h"
#include "link/tests/setup/rig.h"

namespace tpp_test {

/// 20 payload bytes: two fragments at 20-byte packets, the first with 14 of them.
inline Bytes Twenty() {
  Bytes b;
  for (std::uint8_t i = 0; i < 20; ++i) {
    b.push_back(i);
  }
  return b;
}

}  // namespace tpp_test

#endif  // TPP_LINK_TESTS_CHANNEL_TIMER_RIG_H_
