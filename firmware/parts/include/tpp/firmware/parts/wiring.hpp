// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/include/tpp/firmware/parts/wiring.hpp wiring.hpp: the wiring
 * table that generated code fills: which part is on which pin, in which role, and the
 * safe level of an output. @ingroup fw_parts */
#ifndef TPP_FIRMWARE_WIRING_HPP_
#define TPP_FIRMWARE_WIRING_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace tpp::fw {

/// What a wired pin is for.
enum class Role : std::uint8_t {
  Output,  ///< The firmware drives it: an LED, a relay. It has a safe level.
  Input,   ///< The firmware reads it: a button.
  /// The firmware measures it: an analog sensor on an ADC pin. It has no safe level.
  Sensor,
};

/// Which level means "on" (for an output) or "pressed" (for an input).
enum class Active : std::uint8_t {
  High,  ///< The high level.
  Low,   ///< The low level.
};

/// One line of the wiring, as firmware.yaml gives it. Every field is written by the
/// generator: a line that leaves one out does not compile (-Wextra).
struct Wire {
  // No default on purpose: a line of the generator that leaves a field out must not
  // compile.
  // cppcheck-suppress-begin uninitMemberVarNoCtor
  const char* part;   ///< The name of the part, as firmware.yaml gives it.
  std::uint32_t pin;  ///< The pin of the chip.
  Role role;          ///< Output or input.
  /// The level that means "on" (output) or "pressed" (input); parts take it from here.
  Active active = Active::High;
  /// The level (0 or 1) an output has at Boot, in Safe, and after the link was lost for
  /// safe_after. An input ignores it.
  std::uint8_t safe;
  /// True for an output that must not stay away from its safe level when the link is lost
  /// (a relay, a heater). The LED of Blink is not.
  bool needs_link;
  // cppcheck-suppress-end uninitMemberVarNoCtor
  /// The longest time in ms that an output may be away from its safe level without a new
  /// write of the application; then it goes there (holds.hpp). 0: no limit.
  std::uint32_t max_hold_ms = 0;
};

/// The line of the part called name, or null (an empty or unknown name, a null table).
/// @param wiring the wiring table @param name the name of the part @return the line of
/// the part, or null
const Wire* FindWire(std::span<const Wire> wiring, const char* name);

/// True when the table is well formed: every output has a safe level of 0 or 1, no pin is
/// wired twice, and every line has a name. @param wiring the wiring table @return true
/// when the table is well formed
bool WiringValid(std::span<const Wire> wiring);

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_WIRING_HPP_
