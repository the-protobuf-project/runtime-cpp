// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/json.cpp json.cpp: a nanopb message as one line of JSON.
 * @ingroup fw_ctl */
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <pb_common.h>

#include "tpp/ctl/message.hpp"

namespace tpp::ctl {
namespace {

/// A text in quotes, with what JSON cannot hold escaped. @param text the text @return the
/// JSON string
std::string Quoted(std::string_view text) {
  std::string out = "\"";
  for (const char c : text) {
    char code[8];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f) {
      std::snprintf(code, sizeof code, "\\u%04x", static_cast<unsigned>(c));
      out += code;
    } else {
      out += c;
    }
  }
  return out + "\"";
}

/// The value of type T at a place. @param at the place, aligned or not @return a copy of
/// the value
template <class T> T At(const void* at) {
  T value;
  std::memcpy(&value, at, sizeof value);
  return value;
}

/// A float or a double, with as many digits as bring it back. @param at where it is
/// @param size its size in bytes @return the number, or "NaN" or "Infinity" in quotes
std::string Real(const void* at, std::size_t size) {
  const bool wide = size == sizeof(double);
  const double number = wide ? At<double>(at) : static_cast<double>(At<float>(at));
  if (std::isnan(number)) {
    return "\"NaN\"";
  }
  if (std::isinf(number)) {
    return number > 0 ? "\"Infinity\"" : "\"-Infinity\"";
  }
  char text[40];
  std::snprintf(text, sizeof text, "%.*g", wide ? 17 : 9, number);
  return text;
}

/// An enum: its name in quotes, or the number when the proto has none for it. @param row
/// the field @param at where the value is @param size its size in bytes @return the JSON
/// value
std::string Choice(const FieldRow& row, const void* at, std::size_t size) {
  std::int32_t number = 0;
  if (size == 1) {
    number = At<std::uint8_t>(at);
  } else if (size == 2) {
    number = At<std::int16_t>(at);
  } else {
    number = At<std::int32_t>(at);
  }
  for (const EnumRow& v : row.values) {
    if (v.number == number) {
      return Quoted(v.name);
    }
  }
  return std::to_string(number);
}

/// Bytes as hex digits in quotes. @param bytes the bytes @param count how many @return
/// the JSON string
std::string Hex(const pb_byte_t* bytes, std::size_t count) {
  std::string out = "\"";
  for (std::size_t i = 0; i < count; ++i) {
    char pair[3];
    std::snprintf(pair, sizeof pair, "%02x", static_cast<unsigned>(bytes[i]));
    out += pair;
  }
  return out + "\"";
}

/// One value. @param row the field @param field where nanopb has it @param at where the
/// value is @return the value in JSON
std::string Value(const FieldRow& row, const pb_field_iter_t& field, const void* at) {
  const std::size_t size = field.data_size;
  switch (row.type) {
    case Type::Flag:
      return At<std::uint8_t>(at) != 0 ? "true" : "false";
    case Type::Signed:
      return size == 8 ? "\"" + std::to_string(At<std::int64_t>(at)) + "\""
                       : std::to_string(At<std::int32_t>(at));
    case Type::Unsigned:
      return size == 8 ? "\"" + std::to_string(At<std::uint64_t>(at)) + "\""
                       : std::to_string(At<std::uint32_t>(at));
    case Type::Real:
      return Real(at, size);
    case Type::Enum:
      return Choice(row, at, size);
    case Type::Text:
      return Quoted(std::string_view(static_cast<const char*>(at),
                                     strnlen(static_cast<const char*>(at), size)));
    case Type::Bytes:
      if (PB_LTYPE(field.type) == PB_LTYPE_FIXED_LENGTH_BYTES) {
        return Hex(static_cast<const pb_byte_t*>(at), size);
      }
      return Hex(static_cast<const pb_byte_t*>(at) + offsetof(pb_bytes_array_t, bytes),
                 At<pb_size_t>(at));
    case Type::Message:
      return Json(*row.message, at);
  }
  return "null";
}

/// True when the message has the field. @param field where nanopb has it @return true
/// when it is set, and always for a list or a field that is always there
bool Present(const pb_field_iter_t& field) {
  if (field.pSize == nullptr || PB_HTYPE(field.type) == PB_HTYPE_REPEATED) {
    return true;
  }
  if (PB_HTYPE(field.type) == PB_HTYPE_ONEOF) {
    return At<pb_size_t>(field.pSize) == field.tag;
  }
  return At<std::uint8_t>(field.pSize) != 0;
}
}  // namespace

std::string Json(const MessageRow& row, const void* message) {
  std::string out;
  for (const FieldRow& f : row.rows) {
    pb_field_iter_t field;
    if (!pb_field_iter_begin_const(&field, row.fields, message) ||
        !pb_field_iter_find(&field, f.number) || !Present(field)) {
      continue;
    }
    out += (out.empty() ? "" : ",") + Quoted(f.name) + ":";
    if (PB_HTYPE(field.type) != PB_HTYPE_REPEATED) {
      out += Value(f, field, field.pData);
      continue;
    }
    out += "[";
    const std::size_t count = At<pb_size_t>(field.pSize);
    for (std::size_t i = 0; i < count; ++i) {
      out += (i == 0 ? "" : ",") +
             Value(f, field, static_cast<const char*>(field.pData) + i * field.data_size);
    }
    out += "]";
  }
  return "{" + out + "}";
}

}  // namespace tpp::ctl
