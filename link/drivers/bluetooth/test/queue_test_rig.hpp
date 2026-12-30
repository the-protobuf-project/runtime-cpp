// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/queue_test_rig.hpp The rig of queue_test.cc: its
 * constants, types and helpers, apart from its tests. @ingroup link_bluetooth */
#ifndef LINK_DRIVERS_BLUETOOTH_TEST_QUEUE_TEST_RIG_HPP_
#define LINK_DRIVERS_BLUETOOTH_TEST_QUEUE_TEST_RIG_HPP_

#include <atomic>
#include <chrono>
#include <thread>
#include "link/drivers/bluetooth/test/rig.h"

using btfake::Bytes;  ///< Short for btfake::Bytes.
using bttest::Rig;    ///< Short for bttest::Rig.
using bttest::Unit;   ///< Short for bttest::Unit.

/// The tests of the receive queue of the binding, with a helper that sends a burst of
/// units.
class Queue : public bttest::BtTest {
 protected:
  /// The numbered units 0..n-1 from the stack's task, as one burst.
  void Burst(int n) {
    for (int i = 0; i < n; i++) {
      fake.Write(
          Bytes{static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(i >> 8), 7});
    }
    fake.Flush();
  }
};

/// The number a unit carries in its first two bytes, little-endian.
inline int Number(const Bytes& u) {
  return u[0] | u[1] << 8;
}

#endif  // LINK_DRIVERS_BLUETOOTH_TEST_QUEUE_TEST_RIG_HPP_
