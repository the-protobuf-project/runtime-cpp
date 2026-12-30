// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/set_value.cpp set_value.cpp: one plain value of a field of a
 * nanopb message from a text of the command line: a flag, a number, an enum, a text or
 * bytes. @ingroup fw_ctl */
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <cstring>

#include "set_value.hpp"

namespace tpp::ctl {
namespace {

/// Writes a whole number of type T, or says why not. @param at where it is written
/// @param text the number @return "", or what is wrong
template <class T> std::string Whole(void* at, std::string_view text) {
  T number{};
  const auto [end, error] =
      std::from_chars(text.data(), text.data() + text.size(), number);
  if (error == std::errc::result_out_of_range) {
    return "is too large or too small for its type";
  }
  if (error != std::errc() || end != text.data() + text.size()) {
    return "takes a whole number";
  }
  std::memcpy(at, &number, sizeof number);
  return "";
}

/// Writes a float or a double. @param at where it is written @param size its size in
/// bytes @param text the number @return "", or what is wrong
std::string Real(void* at, std::size_t size, const std::string& text) {
  char* rest = nullptr;
  errno = 0;
  const double number = std::strtod(text.c_str(), &rest);
  if (text.empty() || *rest != 0) {
    return "takes a number";
  }
  if (errno == ERANGE && number != 0) {
    return "is too large for its type";
  }
  if (size == sizeof number) {
    std::memcpy(at, &number, size);
  } else {
    const auto small = static_cast<float>(number);
    std::memcpy(at, &small, size);
  }
  return "";
}

/// Writes an enum: a name or a number. @param at where it is written @param size its size
/// in bytes @param row the field @param text the name or the number
/// @return "", or what is wrong
std::string Choice(void* at, std::size_t size, const FieldRow& row,
                   std::string_view text) {
  std::int32_t number = 0;
  std::string names;
  for (const EnumRow& v : row.values) {
    if (text == v.name) {
      return std::memcpy(at, &v.number, std::min(size, sizeof v.number)), "";
    }
    names += (names.empty() ? "" : ", ") + std::string(v.name);
  }
  if (!Whole<std::int32_t>(&number, text).empty()) {
    return "takes one of " + names;
  }
  std::memcpy(at, &number, std::min(size, sizeof number));
  return "";
}

/// Writes hex digits as bytes. nanopb keeps their count in front of them, unless the
/// count is fixed. @param field where nanopb has the field @param at where they are
/// written
/// @param text the hex digits @return "", or what is wrong
std::string Hex(const pb_field_iter_t& field, void* at, std::string_view text) {
  const bool fixed = PB_LTYPE(field.type) == PB_LTYPE_FIXED_LENGTH_BYTES;
  const std::size_t room =
      fixed ? field.data_size : field.data_size - offsetof(pb_bytes_array_t, bytes);
  auto* out =
      static_cast<pb_byte_t*>(at) + (fixed ? 0 : offsetof(pb_bytes_array_t, bytes));
  if (text.size() % 2 != 0) {
    return "takes hex digits, two for each byte";
  }
  const std::size_t count = text.size() / 2;
  if (count > room || (fixed && count != room)) {
    return "takes " + std::string(fixed ? "" : "at most ") + std::to_string(room) +
           " bytes";
  }
  for (std::size_t i = 0; i < count; ++i) {
    const char* pair = text.data() + 2 * i;
    const auto [end, error] = std::from_chars(pair, pair + 2, out[i], 16);
    if (error != std::errc() || end != pair + 2) {
      return "takes hex digits, two for each byte";
    }
  }
  if (!fixed) {
    static_cast<pb_bytes_array_t*>(at)->size = static_cast<pb_size_t>(count);
  }
  return "";
}
}  // namespace

std::string Plain(const FieldRow& row, const pb_field_iter_t& field, void* at,
                  std::string_view text) {
  const std::size_t size = field.data_size;
  switch (row.type) {
    case Type::Flag:
      if (text != "true" && text != "false") {
        return "takes true or false";
      }
      *static_cast<bool*>(at) = text == "true";
      return "";
    case Type::Signed:
      return size == 8 ? Whole<std::int64_t>(at, text) : Whole<std::int32_t>(at, text);
    case Type::Unsigned:
      return size == 8 ? Whole<std::uint64_t>(at, text) : Whole<std::uint32_t>(at, text);
    case Type::Real:
      return Real(at, size, std::string(text));
    case Type::Enum:
      return Choice(at, size, row, text);
    case Type::Text:
      if (text.size() >= size) {
        return "takes at most " + std::to_string(size - 1) + " bytes";
      }
      std::memset(at, 0, size);
      std::memcpy(at, text.data(), text.size());
      return "";
    case Type::Bytes:
      return Hex(field, at, text);
    case Type::Message:
      break;
  }
  return "";
}

}  // namespace tpp::ctl
