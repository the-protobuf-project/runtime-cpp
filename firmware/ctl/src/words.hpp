// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/words.hpp words.hpp: what the source files of the client share:
 * the command line, the words of a line, the lines of standard input, the help texts. Not
 * for a program that uses the client. @ingroup fw_ctl */
#ifndef TPP_CTL_SRC_WORDS_HPP_
#define TPP_CTL_SRC_WORDS_HPP_

#include <cstdio>
#include <string>
#include <vector>

#include "tpp/ctl/key.hpp"
#include "tpp/ctl/table.hpp"

namespace tpp::ctl {

/// Cuts a line into words at blanks. A word may be in 'single' or "double" quotes. False
/// when a quote is not closed. @param line the line @param words where the words are
/// added @return true when every quote is closed
bool Split(const std::string& line, std::vector<std::string>& words);

/// The lines of a file descriptor, read without waiting.
class Lines {
 public:
  /// The lines of fd. @param fd the file descriptor
  explicit Lines(int fd) : fd_(fd) {}
  /// Takes the next whole line; false when none is there yet, or none is left.
  /// @param line where the line goes, without its end @return true when a line was taken
  bool Next(std::string& line);
  /// True when everything was read and taken. @return true at the end
  bool ended() const {
    return ended_ && text_.empty();
  }

 private:
  int fd_;              ///< Where they come from.
  std::string text_;    ///< What was read and not taken yet.
  bool ended_ = false;  ///< Nothing more comes.
};

/// The command line, read.
struct Wish {
  Key key;                            ///< The key of the device, when one is given.
  long timeout = 0;                   ///< Seconds for the call; 0: the method's own.
  long stay = -1;                     ///< Seconds to stay; -1: not given.
  const char* port = nullptr;         ///< The port.
  const MethodRow* method = nullptr;  ///< The command.
  std::vector<std::string> fields;    ///< The words after it.
  std::string wrong;                  ///< What is wrong, or "".
};

/// The method of a word: switch-led, or SwitchLed. Null when there is none.
/// @param program the program @param word the word @return the method, or null
const MethodRow* Find(const Program& program, const char* word);

/// Reads the command line. @param argc how many words @param argv the words
/// @param program the program @return what was asked
Wish ReadWish(int argc, char** argv, const Program& program);

/// Prints how the program is called, and its commands. @param to where it is printed
/// @param program the program
void PrintUsage(std::FILE* to, const Program& program);

/// Prints one command with its fields. @param to where it is printed @param program the
/// program @param method the command
void PrintCommand(std::FILE* to, const Program& program, const MethodRow& method);

}  // namespace tpp::ctl

#endif  // TPP_CTL_SRC_WORDS_HPP_
