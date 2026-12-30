// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/parser_impl.h parser_impl.h: the parser class shared
 * by parser.cc (blocks, macros) and parser_lines.cc (the lines of a block).
 * @ingroup link_tests */
#ifndef TPP_TESTS_VEC_PARSER_IMPL_H_
#define TPP_TESTS_VEC_PARSER_IMPL_H_

#include <map>
#include <string>
#include <vector>

#include "link/tests/vectors/parser/model.h"
#include "link/tests/vectors/parser/parser.h"

namespace linkvec {

/** A macro: where it was defined and its steps. */
struct Macro {
  /** Line of "macro". */
  int line = 0;
  /** The steps of its body. */
  std::vector<Step> steps;
};

/** The state of one parse. Fail records the first error. */
class Parser {
 public:
  /** A parser of the file at path; results go to *out and the first error to *error. */
  Parser(const std::string& path, File* out, ParseError* error)
      : path_(path), out_(out), error_(error) {}

  /** Parses all of text; true when there was no error. */
  bool Run(const std::string& text);

 private:
  /** Records the first error at line and returns false. */
  bool Fail(int line, const std::string& message);
  /** One line of text: strips the comment, splits it into tokens and hands it to the
   * block it belongs to. */
  bool Line(int line, const std::string& raw);
  /** "case NAME" or "macro NAME" outside a block. */
  bool Open(int line, const std::vector<std::string>& tok);
  /** "end": closes the macro or case and checks it. */
  bool Close(int line);
  /** A line inside a case: ref, link, ignore, run or a step. */
  bool CaseLine(int line, const std::vector<std::string>& tok, const std::string& text);
  /** Replaces every "run NAME" by the steps of the macro. */
  bool Expand();
  /** Checks the characters of a case or macro name and that no other block has it. */
  bool UniqueName(int line, const std::string& name);

  /** The file path, for errors. */
  std::string path_;
  /** Where the cases go. */
  File* out_;
  /** Where the first error goes. */
  ParseError* error_;
  /** True after "linkvec 1". */
  bool header_ = false;
  /** True inside a case. */
  bool in_case_ = false;
  /** True inside a macro. */
  bool in_macro_ = false;
  /** The case being read. */
  Case case_;
  /** The name of the macro being read. */
  std::string macro_name_;
  /** The macro being read. */
  Macro macro_;
  /** True when the case had a "link" line. */
  bool link_seen_ = false;
  /** The macros of the file by name. */
  std::map<std::string, Macro> macros_;
  /** The line where each case or macro name was first used. */
  std::map<std::string, int> names_;
};

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_PARSER_IMPL_H_
