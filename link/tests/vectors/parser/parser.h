// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/parser.h parser.h: reads a linkvec 1 file (vectors.md
 * section 2) into cases, macros expanded, every error named by file and line.
 * @ingroup link_tests */
#ifndef TPP_TESTS_VEC_PARSER_H_
#define TPP_TESTS_VEC_PARSER_H_

#include <string>

#include "link/tests/vectors/parser/model.h"

namespace linkvec {

/** Why a file could not be parsed. */
struct ParseError {
  /** The file as given. */
  std::string file;
  /** The 1-based line of the problem; 0 when the file could not be read. */
  int line = 0;
  /** What is wrong. */
  std::string message;

  /** "file:line: message". */
  std::string Format() const {
    return file + ":" + std::to_string(line) + ": " + message;
  }
};

/** Parses text (the content of the file path) into *out. On the first error returns false
 * and fills *error. */
bool ParseText(const std::string& text, const std::string& path, File* out,
               ParseError* error);

/** Reads the file at path and parses it; a file that cannot be read is an error with line
 * 0. */
bool ParseFile(const std::string& path, File* out, ParseError* error);

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_PARSER_H_
