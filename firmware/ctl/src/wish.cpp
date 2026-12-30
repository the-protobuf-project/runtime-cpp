// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/wish.cpp wish.cpp: the command line, read: the options, the
 * port, the command and its fields. @ingroup fw_ctl */
#include <algorithm>
#include <charconv>
#include <cstring>

#include "words.hpp"

namespace tpp::ctl {
namespace {
/// The longest time that an option takes: a day.
constexpr std::uint32_t kMostSeconds = 86400;

/// Reads the whole text as a number from 0 to most into to; false when it is none.
/// @param text the text @param most the largest number
/// @param to where the number is put @return true when it is one
template <class T> bool Number(const char* text, std::uint32_t most, T& to) {
  const char* last = text + std::strlen(text);
  std::uint32_t number = 0;
  const auto [end, error] = std::from_chars(text, last, number);
  if (*text == 0 || error != std::errc() || end != last || number > most) {
    return false;
  }
  to = static_cast<T>(number);
  return true;
}
}  // namespace

const MethodRow* Find(const Program& program, const char* word) {
  const auto is = [word](const MethodRow& m) {
    return std::strcmp(m.command, word) == 0 || std::strcmp(m.name, word) == 0;
  };
  const auto found = std::find_if(program.methods.begin(), program.methods.end(), is);
  return found == program.methods.end() ? nullptr : &*found;
}

Wish ReadWish(int argc, char** argv, const Program& program) {
  Wish wish;
  int at = 1;
  bool numbered = false;
  for (; at < argc && std::strncmp(argv[at], "--", 2) == 0; at += 2) {
    const std::string option = argv[at];
    const char* text = at + 1 < argc ? argv[at + 1] : "";
    if (option == "--key-file") {
      wish.wrong =
          at + 1 < argc ? ReadKey(text, wish.key) : "--key-file needs the path of a file";
    } else if (option == "--key-id") {
      numbered = true;
      if (!Number(text, 255, wish.key.id)) {
        wish.wrong = "--key-id takes a number from 0 to 255";
      }
    } else if (option == "--timeout" || option == "--stay") {
      if (!Number(text, kMostSeconds, option == "--stay" ? wish.stay : wish.timeout)) {
        wish.wrong = option + " takes seconds, 0 to 86400";
      }
    } else {
      wish.wrong =
          "there is no option " + option + " (the fields of a command stand behind it)";
    }
    if (!wish.wrong.empty()) {
      return wish;
    }
  }
  if (numbered && !wish.key.given) {
    return wish.wrong =
               "--key-id is the number of the key of --key-file, which is missing",
           wish;
  }
  if (argc - at < 2) {
    return wish.wrong =
               argc - at == 1 ? "a COMMAND is missing" : "PORT and COMMAND are missing",
           wish;
  }
  wish.port = argv[at];
  wish.method = Find(program, argv[at + 1]);
  if (wish.method == nullptr) {
    wish.wrong = "there is no command " + std::string(argv[at + 1]);
  }
  wish.fields.assign(argv + at + 2, argv + argc);
  return wish;
}

}  // namespace tpp::ctl
