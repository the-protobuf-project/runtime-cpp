// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/core/tests/post_rig.hpp The helpers of post_test.cpp: what the application saw of the records, and a wait for a condition. @ingroup fw_core */
#ifndef TPP_FIRMWARE_CORE_TESTS_POST_RIG_HPP_
#define TPP_FIRMWARE_CORE_TESTS_POST_RIG_HPP_

#include <atomic>
#include <chrono>
#include <thread>

#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

/// What the application saw of the records (on the runner's thread; read by the test thread).
struct Got {
  std::atomic<std::uint32_t> count{0};         ///< How many records.
  std::atomic<std::uint64_t> sum{0};           ///< The sum of the values.
  std::atomic<std::uint32_t> out_of_order{0};  ///< How many came before an earlier one.
  std::uint32_t last = 0;                      ///< The last value of the only sender; the runner's thread only.
};
/// Waits up to a second for the condition.
template <class F> bool Eventually(const F& f) {
  for (int i = 0; i < 1000 && !f(); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return f();
}

#endif  // TPP_FIRMWARE_CORE_TESTS_POST_RIG_HPP_
