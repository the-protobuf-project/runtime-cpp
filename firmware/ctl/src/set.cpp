// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/set.cpp set.cpp: one field of a nanopb message from a text of
 * the command line: its name, its place in a list and its mark; the value itself is
 * set_value.cpp. @ingroup fw_ctl */
#include <algorithm>
#include <charconv>

#include <pb_common.h>

#include "set_value.hpp"
#include "tpp/ctl/message.hpp"

namespace tpp::ctl {
namespace {

/// Cuts the text up to the next dot off path. @param path the path; what is after the dot
/// is left @return the text before the dot
std::string_view Cut(std::string_view& path) {
  const std::size_t dot = std::min(path.find('.'), path.size());
  const std::string_view first = path.substr(0, dot);
  path.remove_prefix(std::min(dot + 1, path.size()));
  return first;
}

/// Finds the place in a list: the one that path names, or the next one for a plain value.
/// count is the count after it. @param row the field
/// @param field where nanopb has it @param path the rest of the path; the place is cut
/// off it @param index where the place is put @param count where the count is put
/// @return "", or what is wrong
std::string Place(const FieldRow& row, const pb_field_iter_t& field,
                  std::string_view& path, std::size_t& index, pb_size_t& count) {
  count = *static_cast<const pb_size_t*>(field.pSize);
  index = count;
  if (row.type == Type::Message || !path.empty()) {
    const std::string_view text = Cut(path);
    const auto [end, error] =
        std::from_chars(text.data(), text.data() + text.size(), index);
    if (text.empty() || error != std::errc() || end != text.data() + text.size()) {
      return "is a list: write its place, --" + std::string(row.name) + ".0" +
             (row.type == Type::Message ? ".FIELD" : "");
    }
    if (index > count) {
      return "has no place " + std::to_string(index) + " yet: the next one is " +
             std::to_string(count);
    }
  }
  if (index >= field.array_size) {
    return "takes at most " + std::to_string(field.array_size) + " values";
  }
  count = std::max(count, static_cast<pb_size_t>(index + 1));
  return "";
}

/// Notes that the field is there. A oneof has one member at a time. @param field where
/// nanopb has it @param count the count of a list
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

std::string Set(const MessageRow& row, void* message, std::string_view path,
                std::optional<std::string_view> value) {
  std::string name(Cut(path));
  std::replace(name.begin(), name.end(), '-', '_');
  const auto found = std::find_if(row.rows.begin(), row.rows.end(),
                                  [&name](const FieldRow& f) { return name == f.name; });
  pb_field_iter_t field;
  if (found == row.rows.end() || !pb_field_iter_begin(&field, row.fields, message) ||
      !pb_field_iter_find(&field, found->number)) {
    return "there is no field " + name;
  }
  const auto wrong = [&name](const std::string& why) {
    return why.empty() ? why : name + " " + why;
  };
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
      return value == "{}" ? ""
                           : wrong("is a message: write --" + name +
                                   ".FIELD, or {} for an empty one");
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
