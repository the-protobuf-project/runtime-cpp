// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/handover_test_rig.hpp The rig of handover_test.cc: its
 * constants, types and helpers, apart from its tests. @ingroup link_shared */
#ifndef LINK_DRIVERS_SHARED_HANDOVER_TEST_RIG_HPP_
#define LINK_DRIVERS_SHARED_HANDOVER_TEST_RIG_HPP_

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <deque>
#include <thread>
#include <vector>
#include "gtest/gtest.h"
#include "link/drivers/shared/handover.h"
#include "tpp/link.h"

/// A queue with its memory (aligned to 8, as init asks).
class Queue {
 public:
  /// A queue of slots records of record_bytes.
  Queue(std::uint32_t slots, std::uint32_t record_bytes)
      : mem_((tpp_link_handover_memory_size(slots, record_bytes) + 7) / 8) {
    EXPECT_EQ(tpp_link_handover_init(&q_, mem_.data(),
                                     static_cast<std::uint32_t>(mem_.size() * 8), slots,
                                     record_bytes),
              TPP_LINK_OK);
  }
  /// The queue.
  tpp_link_handover* get() {
    return &q_;
  }
  /// Puts v as one record; the result of put.
  std::int32_t Put(std::uint32_t v) {
    return tpp_link_handover_put(&q_, &v, sizeof v);
  }
  /// The next record as a number, or -1 when there is none.
  std::int64_t Take() {
    std::uint32_t v = 0, len = 99;
    EXPECT_EQ(tpp_link_handover_get(&q_, &v, sizeof v, &len), TPP_LINK_OK);
    if (len == 0) {
      return -1;
    }
    EXPECT_EQ(len, sizeof v);
    return v;
  }

 private:
  std::vector<std::uint64_t> mem_;  ///< The memory of the queue.
  tpp_link_handover q_ = {};        ///< The queue.
};

#endif  // LINK_DRIVERS_SHARED_HANDOVER_TEST_RIG_HPP_
