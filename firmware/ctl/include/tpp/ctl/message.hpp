// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/include/tpp/ctl/message.hpp message.hpp: fields of a nanopb message
 * by name: a text of the command line goes in, one line of JSON comes out.
 * @ingroup fw_ctl */
#ifndef TPP_CTL_MESSAGE_HPP_
#define TPP_CTL_MESSAGE_HPP_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "tpp/ctl/table.hpp"

namespace tpp::ctl {

/// Memory for one message, all zero, aligned for every type.
class Memory {
 public:
  /// Memory for a message of this row. @param row the row of the message
  explicit Memory(const MessageRow& row)
      : words_(row.size / sizeof(std::max_align_t) + 1) {}
  /// The message. @return the message
  void* data() {
    return words_.data();
  }
  /// The message, to read. @return the message
  const void* data() const {
    return words_.data();
  }

 private:
  std::vector<std::max_align_t> words_;  ///< The bytes.
};

/// Sets one field. path is NAME, NAME.INNER for a field of a message, NAME.0.INNER for
/// one in a list of messages; a list of plain values grows by one with each call. No
/// value means true for a bool; the value {} makes a message present and empty. Returns
/// "" or what is wrong, a sentence without its full stop. @param row the row of the
/// message @param message the message @param path the path of the field @param value the
/// value as text, or none @return an empty string, or what is wrong
std::string Set(const MessageRow& row, void* message, std::string_view path,
                std::optional<std::string_view> value);

/// Reads words such as --name value, --name=value and --flag into a new message. The
/// texts that a request has by itself are filled in first. error gets "" or what is
/// wrong. @param row the row of the message @param words the words of the command line
/// @param error receives an empty string, or what is wrong @return the message
Memory ReadFields(const MessageRow& row, const std::vector<std::string>& words,
                  std::string& error);

/// One line of JSON with the names of the proto. A field that is absent is left out, and
/// one that is 0 is not; a 64-bit number is in quotes, bytes are hex digits. @param row
/// the row of the message @param message the message @return the line of JSON
std::string Json(const MessageRow& row, const void* message);

}  // namespace tpp::ctl

#endif  // TPP_CTL_MESSAGE_HPP_
