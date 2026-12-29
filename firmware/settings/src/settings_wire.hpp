// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/settings/src/settings_wire.hpp settings_wire.hpp: just enough of the protobuf wire format for the record of the settings: numbers and short bytes. Private to the settings. @ingroup fw_settings */
#ifndef TPP_FIRMWARE_SRC_SETTINGS_WIRE_HPP_
#define TPP_FIRMWARE_SRC_SETTINGS_WIRE_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/firmware/settings/settings.hpp"

namespace tpp::fw::wire {

/// One field of a record.
struct Field {
  std::uint32_t number = 0;          ///< The field number.
  std::uint32_t type = 0;            ///< The wire type: 0 a number, 2 bytes, 1 and 5 something that no setting has.
  std::uint64_t value = 0;           ///< The number of type 0.
  std::span<const std::byte> bytes;  ///< The bytes of type 2.
};
/// How the reading of one field ended.
enum class Step : std::uint8_t {
  Field,  ///< One more field.
  End,    ///< The record has no more.
  Bad,    ///< The bytes are no protobuf.
};

/// Reads the field at at and moves at behind it.
Step Next(std::span<const std::byte> in, std::size_t& at, Field& out);
/// Turns a field into the value of row. False when it has another type or is outside the range.
bool Take(const Field& field, const SettingRow& row, SettingValue& out);
/// Writes the field number with value at at and moves at behind it. False when out has no room.
bool Put(std::span<std::byte> out, std::size_t& at, std::int32_t number, const SettingValue& value);
/// True when value is inside the range of row; its kind is not looked at.
bool InRange(const SettingRow& row, const SettingValue& value);

}  // namespace tpp::fw::wire

#endif  // TPP_FIRMWARE_SRC_SETTINGS_WIRE_HPP_
