// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/pins/src/pin_memory.cpp pin_memory.cpp: the note of the commanded
 * outputs in the retained block. It keeps no copy: every call reads the note, changes it
 * and writes it back with a new check value. @ingroup fw_pins */
#include "tpp/firmware/pins/pin_memory.hpp"

#include <cstddef>
#include <cstring>

namespace tpp::fw {
namespace {
/// "TPP" and the layout number 1, the start of the check value: a change of the struct
/// changes it.
constexpr std::uint32_t kPinsSeed = 0x54505001u;

/// Where the note is in the retained memory of the chip; null when it has no room for it.
/// @return the place, or null
unsigned char* Place() {
  void* block = nullptr;
  std::uint32_t size = 0;
  if (tpp_hw_retained(&block, &size) != TPP_LINK_OK || block == nullptr ||
      size < kPinsOffset + sizeof(RetainedPins)) {
    return nullptr;
  }
  return static_cast<unsigned char*>(block) + kPinsOffset;
}
/// FNV-1a over the words before the check value, from the seed. @param note the note
/// @return the check value
std::uint32_t Check(const RetainedPins& note) {
  std::uint32_t h = (2166136261u ^ kPinsSeed) * 16777619u;
  const auto* p = reinterpret_cast<const unsigned char*>(&note);
  for (std::size_t i = 0; i < offsetof(RetainedPins, check); ++i) {
    h = (h ^ p[i]) * 16777619u;
  }
  return h;
}
/// The note at where, or an empty one when it is damaged. @param where the place of the
/// note @return the note
RetainedPins Load(const unsigned char* where) {
  RetainedPins note;
  std::memcpy(&note, where, sizeof note);
  return note.check == Check(note) ? note : RetainedPins{};
}
/// Writes the note to where with its check value. @param where the place of the note
/// @param note the note; its check value is set
void Store(unsigned char* where, RetainedPins& note) {
  note.check = Check(note);
  std::memcpy(where, &note, sizeof note);
}
/// True when wiring has a line for pin. @param wiring the wiring @param pin the pin
/// @return true when it has
bool Wired(std::span<const Wire> wiring, std::uint32_t pin) {
  for (const Wire& w : wiring) {
    if (w.pin == pin) {
      return true;
    }
  }
  return false;
}
}  // namespace

void RememberPin(std::uint32_t pin, bool output, std::uint8_t safe) {
  unsigned char* where = Place();
  if (where == nullptr || pin > 63u) {
    return;
  }
  RetainedPins note = Load(where);
  const std::uint32_t bit = std::uint32_t{1} << (pin & 31u);
  std::uint32_t& pins = note.pins[pin >> 5];
  std::uint32_t& high = note.safe[pin >> 5];
  pins = output ? pins | bit : pins & ~bit;
  high = output && safe != 0 ? high | bit : high & ~bit;
  Store(where, note);
}

void DriveRememberedPins(std::span<const Wire> wiring) {
  unsigned char* where = Place();
  if (where == nullptr) {
    return;
  }
  RetainedPins note = Load(where);
  for (std::uint32_t pin = 0; pin < 64u; ++pin) {
    const std::uint32_t bit = std::uint32_t{1} << (pin & 31u);
    if ((note.pins[pin >> 5] & bit) == 0) {
      continue;
    }
    const std::int32_t safe = (note.safe[pin >> 5] & bit) != 0 ? 1 : 0;
    if (Wired(wiring, pin) ||
        tpp_hw_pin_setup(pin, TPP_HW_PIN_OUTPUT, safe) == TPP_LINK_OK) {
      note.pins[pin >> 5] &= ~bit;
    }
  }
  Store(where, note);
}

}  // namespace tpp::fw
