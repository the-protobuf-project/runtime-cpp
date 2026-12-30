// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/pins/src/pin_rules.cpp pin_rules.cpp: the order of the pin rules: the
 * chip, the board, the wiring, the switch. @ingroup fw_pins */
#include "tpp/firmware/pins/pin_rules.hpp"

namespace tpp::fw {

PinRules::PinRules(const BoardPins& board, std::span<const Wire> wiring, bool open)
    : board_(board), open_(open) {
  for (const Wire& w : wiring) {
    if (w.pin < 64u) {
      wired_ |= std::uint64_t{1} << w.pin;
    }
  }
}

PinVerdict PinRules::check(std::int32_t pin) const {
  if (pin < 0 || pin > 63) {
    return PinVerdict::NoSuchPin;
  }
  const std::uint64_t bit = std::uint64_t{1} << pin;
  if ((board_.exist & bit) == 0) {
    return PinVerdict::NoSuchPin;
  }
  if ((board_.refused & bit) != 0) {
    return PinVerdict::Board;
  }
  if ((wired_ & bit) != 0) {
    return PinVerdict::Wired;
  }
  return open_ ? PinVerdict::Allowed : PinVerdict::Closed;
}

}  // namespace tpp::fw
