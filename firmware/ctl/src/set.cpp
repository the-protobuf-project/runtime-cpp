// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/ctl/src/set.cpp set.cpp: one field of a nanopb message from a text of the command line. @ingroup fw_ctl */
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <cstring>

#include <pb_common.h>

#include "tpp/ctl/message.hpp"

namespace tpp::ctl {
namespace {

/// Writes a whole number of type T, or says why not. @param at where it is written @param text the number @return "", or what is wrong
template <class T> std::string Whole(void* at, std::string_view text) {
  T number{};
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
  if (error == std::errc::result_out_of_range) {
    return "is too large or too small for its type";
  }
  if (error != std::errc() || end != text.data() + text.size()) {
    return "takes a whole number";
  }
  std::memcpy(at, &number, sizeof number);
  return "";
}

/// Writes a float or a double. @param at where it is written @param size its size in bytes @param text the number @return "", or what is wrong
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

/// Writes an enum: a name or a number. @param at where it is written @param size its size in bytes @param row the field @param text the name or the number
/// @return "", or what is wrong
std::string Choice(void* at, std::size_t size, const FieldRow& row, std::string_view text) {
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

/// Writes hex digits as bytes. nanopb keeps their count in front of them, unless the count is fixed. @param field where nanopb has the field @param at where they are written
/// @param text the hex digits @return "", or what is wrong
std::string Hex(const pb_field_iter_t& field, void* at, std::string_view text) {
  const bool fixed = PB_LTYPE(field.type) == PB_LTYPE_FIXED_LENGTH_BYTES;
  const std::size_t room = fixed ? field.data_size : field.data_size - offsetof(pb_bytes_array_t, bytes);
  auto* out = static_cast<pb_byte_t*>(at) + (fixed ? 0 : offsetof(pb_bytes_array_t, bytes));
  if (text.size() % 2 != 0) {
    return "takes hex digits, two for each byte";
  }
  const std::size_t count = text.size() / 2;
  if (count > room || (fixed && count != room)) {
    return "takes " + std::string(fixed ? "" : "at most ") + std::to_string(room) + " bytes";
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

/// Writes one plain value at its place. @param row the field @param field where nanopb has it @param at where it is written @param text the value
/// @return "", or what is wrong
std::string Plain(const FieldRow& row, const pb_field_iter_t& field, void* at, std::string_view text) {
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

/// Cuts the text up to the next dot off path. @param path the path; what is after the dot is left @return the text before the dot
std::string_view Cut(std::string_view& path) {
  const std::size_t dot = std::min(path.find('.'), path.size());
  const std::string_view first = path.substr(0, dot);
  path.remove_prefix(std::min(dot + 1, path.size()));
  return first;
}

/// Finds the place in a list: the one that path names, or the next one for a plain value. count is the count after it. @param row the field
/// @param field where nanopb has it @param path the rest of the path; the place is cut off it @param index where the place is put @param count where the count is put
/// @return "", or what is wrong
std::string Place(const FieldRow& row, const pb_field_iter_t& field, std::string_view& path, std::size_t& index, pb_size_t& count) {
  count = *static_cast<const pb_size_t*>(field.pSize);
  index = count;
  if (row.type == Type::Message || !path.empty()) {
    const std::string_view text = Cut(path);
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), index);
    if (text.empty() || error != std::errc() || end != text.data() + text.size()) {
      return "is a list: write its place, --" + std::string(row.name) + ".0" + (row.type == Type::Message ? ".FIELD" : "");
    }
    if (index > count) {
      return "has no place " + std::to_string(index) + " yet: the next one is " + std::to_string(count);
    }
  }
  if (index >= field.array_size) {
    return "takes at most " + std::to_string(field.array_size) + " values";
  }
  count = std::max(count, static_cast<pb_size_t>(index + 1));
  return "";
}

/// Notes that the field is there. A oneof has one member at a time. @param field where nanopb has it @param count the count of a list
/// @return "", or what is wrong
std::string Mark(const pb_field_iter_t& field, pb_size_t count) {
  if (field.pSize == nullptr) {
    return "";
  }
  if (PB_HTYPE(field.type) == PB_HTYPE_REPEATED) {
    if (field.pSize != &field.array_size) {
      *static_cast<pb_size_t*>(field.pSize) = count;
    }
  } else if (PB_HTYPE(field.type) == PB_HTYPE_ONEOF) {
    auto& which = *static_cast<pb_size_t*>(field.pSize);
    if (which != 0 && which != field.tag) {
      return "cannot be given with another field of the same choice";
    }
    which = field.tag;
  } else {
    *static_cast<bool*>(field.pSize) = true;
  }
  return "";
}
}  // namespace

std::string Set(const MessageRow& row, void* message, std::string_view path, std::optional<std::string_view> value) {
  std::string name(Cut(path));
  std::replace(name.begin(), name.end(), '-', '_');
  const auto found = std::find_if(row.rows.begin(), row.rows.end(), [&name](const FieldRow& f) { return name == f.name; });
  pb_field_iter_t field;
  if (found == row.rows.end() || !pb_field_iter_begin(&field, row.fields, message) || !pb_field_iter_find(&field, found->number)) {
    return "there is no field " + name;
  }
  const auto wrong = [&name](const std::string& why) { return why.empty() ? why : name + " " + why; };
  std::size_t index = 0;
  pb_size_t count = 0;
  if (PB_HTYPE(field.type) == PB_HTYPE_REPEATED) {
    if (const std::string why = Place(*found, field, path, index, count); !why.empty()) {
      return wrong(why);
    }
  }
  if (const std::string why = Mark(field, count); !why.empty()) {
    return wrong(why);
  }
  void* at = static_cast<char*>(field.pData) + index * field.data_size;
  if (found->type == Type::Message) {
    if (path.empty()) {
      return value == "{}" ? "" : wrong("is a message: write --" + name + ".FIELD, or {} for an empty one");
    }
    const std::string inner = Set(*found->message, at, path, value);
    return inner.empty() ? inner : name + ": " + inner;
  }
  if (!path.empty()) {
    return wrong("has no fields");
  }
  if (!value && found->type != Type::Flag) {
    return wrong("needs a value");
  }
  return wrong(Plain(*found, field, at, value.value_or("true")));
}

}  // namespace tpp::ctl
