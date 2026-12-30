// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/pins/include/tpp/firmware/pins/pin_memory.hpp pin_memory.hpp: which
 * pins commands drive, kept over a restart. A panic may restart the processor and leave
 * the pads as they are: a pin that a command had driven then stays on, and the new
 * program does not know it. So the commanded outputs and their safe levels are noted in
 * the last 20 of the first 64 bytes of the retained block, behind the crash loop rule and
 * the fault counters, with a check value of their own. A note that is damaged, or a chip
 * without that memory, means "no pin". @ingroup fw_pins */
#ifndef TPP_FIRMWARE_PIN_MEMORY_HPP_
#define TPP_FIRMWARE_PIN_MEMORY_HPP_

#include <cstdint>
#include <span>
#include <type_traits>

#include "tpp/firmware/health/counts.hpp"
#include "tpp/firmware/parts/wiring.hpp"

namespace tpp::fw {

/// The note as the retained block holds it: one bit for each pin 0 to 63, in two halves,
/// so that nothing needs an alignment of 8.
struct RetainedPins {
  std::uint32_t pins[2]{};  ///< The pins that are commanded outputs: 0 to 31, 32 to 63.
  std::uint32_t safe[2]{};  ///< The safe level of each of them.
  std::uint32_t check = 0;  ///< The check value of the four words before it.
};
static_assert(std::has_unique_object_representations_v<RetainedPins> &&
                  sizeof(RetainedPins) == 20,
              "plain bytes, no padding");

/// Where the note starts in the retained block.
inline constexpr std::uint32_t kPinsOffset = kCountsOffset + sizeof(RetainedCounts);
static_assert(
    kPinsOffset == 44 && kPinsOffset + sizeof(RetainedPins) == 64,
    "hw.h promises 64 bytes: the three parts fill them (write_budget.hpp comes behind)");

/// Notes that pin (0 to 63) is a commanded output with this safe level (0 or 1), or, with
/// output false, that it is none any more. Does nothing on a chip without the memory.
/// @param pin the pin, 0 to 63 @param output true for a commanded output, false when it
/// is none any more @param safe its safe level, 0 or 1
void RememberPin(std::uint32_t pin, bool output, std::uint8_t safe);
/// Makes every noted pin an output at its safe level, in one action each, and forgets it;
/// one that the chip refuses stays noted. A pin that wiring names is only forgotten: the
/// wiring says what it is now. The first act of Runner::boot. @param wiring the wiring
/// table
void DriveRememberedPins(std::span<const Wire> wiring);

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_PIN_MEMORY_HPP_
