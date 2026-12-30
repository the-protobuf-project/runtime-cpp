// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/src/settings_wire.cpp settings_wire.cpp: reading and writing
 * the fields of the record of the settings, and the value of a setting in a record. Every
 * length is checked: the bytes come from flash. @ingroup fw_settings */
#include "settings_wire.hpp"

#include <cstring>

namespace tpp::fw::wire {
namespace {
/// Reads a varint of at most 64 bits. @param in the bytes @param at where it starts;
/// moved behind it @param v receives the number @return false when it is cut or too long
bool Varint(std::span<const std::byte> in, std::size_t& at, std::uint64_t& v) {
  v = 0;
  for (unsigned shift = 0; shift < 64; shift += 7) {
    if (at >= in.size()) {
      return false;
    }
    const auto b = std::to_integer<std::uint64_t>(in[at++]);
    if (shift == 63 && b > 1u) {
      return false;
    }
    v |= (b & 0x7Fu) << shift;
    if ((b & 0x80u) == 0) {
      return true;
    }
  }
  return false;
}
/// Writes a varint. @param out the bytes @param at where it goes; moved behind it
/// @param v the number @return false when out has no room
bool PutVarint(std::span<std::byte> out, std::size_t& at, std::uint64_t v) {
  while (at < out.size()) {
    const auto low = static_cast<std::byte>(v & 0x7Fu);
    v >>= 7;
    out[at++] = v != 0 ? low | std::byte{0x80} : low;
    if (v == 0) {
      return true;
    }
  }
  return false;
}
}  // namespace

Step Next(std::span<const std::byte> in, std::size_t& at, Field& out) {
  if (at >= in.size()) {
    return Step::End;
  }
  std::uint64_t key = 0;
  if (!Varint(in, at, key) || key < 8u || key > 0xFFFFFFFFu) {
    return Step::Bad;
  }
  out = Field{
      static_cast<std::uint32_t>(key >> 3), static_cast<std::uint32_t>(key & 7u), 0, {}};
  if (out.type == 0) {
    return Varint(in, at, out.value) ? Step::Field : Step::Bad;
  }
  std::uint64_t len = out.type == 1 ? 8 : 4;
  if (out.type == 2 ? !Varint(in, at, len) : out.type != 1 && out.type != 5) {
    return Step::Bad;
  }
  if (len > in.size() - at) {
    return Step::Bad;
  }
  out.bytes = in.subspan(at, static_cast<std::size_t>(len));
  at += static_cast<std::size_t>(len);
  return Step::Field;
}

bool InRange(const SettingRow& row, const SettingValue& value) {
  if (row.kind == SettingKind::Flag) {
    return value.number == 0 || value.number == 1;
  }
  if (row.kind == SettingKind::Bytes) {
    return value.size <= SettingValue::kMaxBytes && value.size >= row.min &&
           value.size <= row.max;
  }
  return value.number >= row.min && value.number <= row.max;
}

bool Take(const Field& field, const SettingRow& row, SettingValue& out) {
  SettingValue v;
  v.kind = row.kind;
  if (row.kind == SettingKind::Bytes) {
    if (field.type != 2 || field.bytes.size() > SettingValue::kMaxBytes) {
      return false;
    }
    v.size = static_cast<std::uint8_t>(field.bytes.size());
    if (v.size != 0) {
      std::memcpy(v.bytes, field.bytes.data(), v.size);
    }
  } else {
    if (field.type != 0) {
      return false;
    }
    v.number = static_cast<std::int64_t>(field.value);
  }
  if (!InRange(row, v)) {
    return false;
  }
  out = v;
  return true;
}

bool Put(std::span<std::byte> out, std::size_t& at, std::int32_t number,
         const SettingValue& value) {
  const bool bytes = value.kind == SettingKind::Bytes;
  if (!PutVarint(out, at, static_cast<std::uint64_t>(number) << 3 | (bytes ? 2u : 0u))) {
    return false;
  }
  if (!bytes) {
    return PutVarint(
        out, at,
        static_cast<std::uint64_t>(
            value.number));  // a negative number has ten bytes, as protobuf writes it
  }
  if (!PutVarint(out, at, value.size) || out.size() - at < value.size) {
    return false;
  }
  if (value.size != 0) {
    std::memcpy(out.data() + at, value.bytes, value.size);
  }
  at += value.size;
  return true;
}

SettingValue Default(const SettingRow& row) {
  SettingValue v;
  v.kind = row.kind;
  v.number = row.fallback;
  return v;
}

bool Stored(std::span<const std::byte> record, const SettingRow& row, SettingValue& out) {
  bool found = false;
  std::size_t at = 0;
  Field field;
  while (Next(record, at, field) == Step::Field) {
    if (field.number == static_cast<std::uint32_t>(row.number)) {
      found = Take(field, row, out);
    }
  }
  return found;
}

SettingValue Effective(std::span<const std::byte> record, const SettingRow& row) {
  SettingValue v;
  return Stored(record, row, v) ? v : Default(row);
}

}  // namespace tpp::fw::wire
