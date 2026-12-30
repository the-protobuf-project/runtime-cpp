// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/rig/example_support.hpp What api.md section 1.2 leaves out so
 * that the example compiles: a board (the clock, the sleep) and a Ble transport. Nothing
 * here is part of the library; a real device writes its own. @ingroup link_tests */
#ifndef TPP_TESTS_CPP_EXAMPLE_SUPPORT_HPP_
#define TPP_TESTS_CPP_EXAMPLE_SUPPORT_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/link.hpp"

/// The board: a millisecond clock, the uptime and a sleep. Stubs that count a fake clock.
namespace board {
/// A fake clock in milliseconds.
inline std::uint64_t& clock_ms() {
  static std::uint64_t t = 0;
  return t;
}
/// The time now, in milliseconds.
inline std::uint64_t ms() {
  return clock_ms();
}
/// The uptime in seconds.
inline std::uint32_t uptime_s() {
  return static_cast<std::uint32_t>(clock_ms() / 1000u);
}
/// Sleeps until t (the fake clock jumps there; a sleep with nothing to wake for is one
/// second).
inline void sleep_until(std::uint64_t t) {
  clock_ms() = t > clock_ms() && t != UINT64_MAX ? t : clock_ms() + 1000u;
}
}  // namespace board

/// A BLE-like transport: 20-byte units, whole, checked, ordered, reliable. Sends go
/// nowhere; nothing ever arrives.
class Ble {
 public:
  /// The six facts (api.md section 7).
  tpp::link::Facts facts() const {
    return {.mtu = 20,
            .boundaries = true,
            .integrity = true,
            .ordered = true,
            .reliable = true};
  }
  /// Hands a unit to the stack: here, counts it.
  tpp::link::Status send(std::span<const std::byte> unit) {
    sent += unit.size();
    return tpp::link::Status::Ok;
  }
  /// Passes in what arrived: nothing.
  tpp::link::Result<std::size_t> receive(std::span<std::byte>) {
    return std::size_t{0};
  }
  /// True when a central is connected and has enabled notifications.
  bool connected() const {
    return true;
  }
  /// Bytes handed to send.
  std::size_t sent = 0;
};

#endif  // TPP_TESTS_CPP_EXAMPLE_SUPPORT_HPP_
