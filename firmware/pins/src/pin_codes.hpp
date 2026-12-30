// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/pins/src/pin_codes.hpp pin_codes.hpp: what the rules and the chip
 * answer, as an ending for the one who asked. Private to the pin desk. @ingroup fw_pins
 */
#ifndef TPP_FIRMWARE_SRC_PIN_CODES_HPP_
#define TPP_FIRMWARE_SRC_PIN_CODES_HPP_

#include "tpp/firmware/pins/pin_desk.hpp"

namespace tpp::fw::pins {

/// The pin has no row.
inline constexpr Ending kNotSetUp{code::kFailedPrecondition, "set the pin up first"};
/// Every row is taken.
inline constexpr Ending kNoRoom{code::kResourceExhausted, "too many pins set up"};

/// What a refused pin is told; OK for a pin that a command may use. @param verdict the
/// verdict of the rules @return the ending
constexpr Ending Verdict(PinVerdict verdict) {
  switch (verdict) {
    case PinVerdict::Allowed:
      return {};
    case PinVerdict::NoSuchPin:
      return {code::kOutOfRange, "no such pin"};
    case PinVerdict::Board:
      return {code::kPermissionDenied, "the board needs this pin"};
    case PinVerdict::Wired:
      return {code::kPermissionDenied, "the pin has a part"};
    case PinVerdict::Closed:
      return {code::kPermissionDenied, "pins are not open"};
  }
  return {code::kInternal, "internal"};
}
/// What a code of the hw means for the one who asked. @param rc the code of the hw
/// @return the ending
constexpr Ending OfHw(std::int32_t rc) {
  switch (rc) {
    case TPP_LINK_OK:
      return {};
    case TPP_LINK_E_UNSUPPORTED:
      return {code::kUnimplemented, "the chip cannot do it"};
    case TPP_LINK_E_INVALID_ARGUMENT:
      return {code::kInvalidArgument, "the chip refused it"};
    case TPP_LINK_E_BUSY:
      return {code::kUnavailable, "the chip is busy: retry"};
    default:
      return {code::kInternal, "the pin failed"};
  }
}

}  // namespace tpp::fw::pins

#endif  // TPP_FIRMWARE_SRC_PIN_CODES_HPP_
