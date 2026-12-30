// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/words.cpp words.cpp: words, lines and the fields that they
 * give. @ingroup fw_ctl */
#include <poll.h>
#include <unistd.h>

#include <cstring>

#include "tpp/ctl/message.hpp"
#include "words.hpp"

namespace tpp::ctl {

bool Split(const std::string& line, std::vector<std::string>& words) {
  std::string word;
  char quote = 0;
  bool open = false;  // a word has begun; it may be empty, as in ""
  for (const char c : line) {
    if (quote != 0) {
      if (c == quote) {
        quote = 0;
      } else {
        word += c;
      }
    } else if (c == '"' || c == '\'') {
      quote = c;
      open = true;
    } else if (c == ' ' || c == '\t' || c == '\r') {
      if (open) {
        words.push_back(word);
      }
      word.clear();
      open = false;
    } else {
      word += c;
      open = true;
    }
  }
  if (open) {
    words.push_back(word);
  }
  return quote == 0;
}

bool Lines::Next(std::string& line) {
  std::size_t cut = text_.find('\n');
  while (cut == std::string::npos && !ended_) {
    pollfd ready{fd_, POLLIN, 0};
    if (poll(&ready, 1, 0) <= 0) {
      return false;
    }
    char more[512];
    const ssize_t count = read(fd_, more, sizeof more);
    if (count <= 0) {
      ended_ = true;
    } else {
      text_.append(more, static_cast<std::size_t>(count));
    }
    cut = text_.find('\n');
  }
  if (text_.empty()) {
    return false;
  }
  line = text_.substr(0, cut);
  text_.erase(0, cut == std::string::npos ? cut : cut + 1);
  return true;
}

Memory ReadFields(const MessageRow& row, const std::vector<std::string>& words,
                  std::string& error) {
  Memory message(row);
  error.clear();
  for (const FieldRow& f : row.rows) {
    if (f.fill != nullptr) {
      error = Set(row, message.data(), f.name, f.fill);
    }
  }
  for (std::size_t i = 0; i < words.size() && error.empty(); ++i) {
    const std::string& word = words[i];
    if (word.size() < 3 || word.compare(0, 2, "--") != 0) {
      error = "'" + word + "' is no field: write --NAME VALUE";
      break;
    }
    const std::size_t equal = word.find('=');
    std::optional<std::string_view> value;
    if (equal != std::string::npos) {
      value = std::string_view(word).substr(equal + 1);
    } else if (i + 1 < words.size() && words[i + 1].compare(0, 2, "--") != 0) {
      value = words[++i];
    }
    error = Set(
        row, message.data(),
        std::string_view(word).substr(2, equal == std::string::npos ? equal : equal - 2),
        value);
  }
  return message;
}

}  // namespace tpp::ctl
