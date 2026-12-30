// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/parser_lines.cc parser_lines.cc: the lines inside a
 * block (ref, link, ignore, steps), the tokens of a line and reading a file.
 * @ingroup link_tests */
#include <cstdio>

#include "link/tests/vectors/harness/links.h"
#include "link/tests/vectors/parser/names.h"
#include "link/tests/vectors/parser/parser_impl.h"
#include "link/tests/vectors/parser/step_parse.h"

namespace linkvec {

/// A line inside a case: ref, link, ignore, run or a step; false after recording an
/// error.
bool Parser::CaseLine(int line, const std::vector<std::string>& tok,
                      const std::string& text) {
  const bool early = case_.steps.empty();
  if (tok[0] == "ref") {
    case_.ref += (case_.ref.empty() ? "" : " ") + text.substr(3 < text.size() ? 4 : 3);
    return true;
  }
  if (tok[0] == "link" || tok[0] == "ignore") {
    if (!early) {
      return Fail(line, tok[0] + ": only before the first step of a case");
    }
    std::string why;
    if (tok[0] == "ignore") {
      std::uint32_t code = 0;
      if (tok.size() != 3 || tok[1] != "event" || !LookupEvent(tok[2], &code)) {
        return Fail(line, "ignore: expected 'ignore event NAME' with a known event");
      }
      case_.ignored.push_back(tok[2]);
      return true;
    }
    link_seen_ = true;
    for (std::size_t i = 1; i < tok.size(); ++i) {
      const std::size_t eq = tok[i].find('=');
      if (eq == std::string::npos ||
          !ApplyLinkKey(tok[i].substr(0, eq), tok[i].substr(eq + 1), &case_.link, &why)) {
        return Fail(line, eq == std::string::npos
                              ? "link: expected key=value, got '" + tok[i] + "'"
                              : why);
      }
    }
    return true;
  }
  Step st;
  std::string why;
  if (!ParseStep(tok, text, line, &st, &why)) {
    return Fail(line, why);
  }
  case_.steps.push_back(st);
  return true;
}

/// One line of text: strips the comment, splits it into tokens and hands it to the block
/// it belongs to.
bool Parser::Line(int line, const std::string& raw) {
  std::string text = raw.substr(0, raw.find('#'));
  std::vector<std::string> tok;
  std::string cur;
  for (const char c : text + " ") {
    if (c == ' ' || c == '\t' || c == '\r') {
      if (!cur.empty()) {
        tok.push_back(cur);
      }
      cur.clear();
    } else {
      cur.push_back(c);
    }
  }
  if (tok.empty()) {
    return true;
  }
  text = text.substr(text.find(tok[0]));
  while (!text.empty() &&
         (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
    text.pop_back();
  }
  if (!header_) {
    header_ = true;
    return (tok.size() == 2 && tok[0] == "linkvec" && tok[1] == "1") ||
           Fail(line, "the first line must be 'linkvec 1'");
  }
  if (!in_case_ && !in_macro_) {
    return Open(line, tok);
  }
  if (tok[0] == "end" && tok.size() == 1) {
    return Close(line);  // "end call=N -> RESULT" is a step of a case (streaming calls),
                         // not the end of the block
  }
  if (tok[0] == "end" && !in_case_) {
    return Fail(line, "a macro holds only steps of a case; 'end' takes no argument");
  }
  if (tok[0] == "case" || tok[0] == "macro") {
    return Fail(line, "'" + tok[0] + "' inside a block: 'end' is missing");
  }
  if (in_case_) {
    return CaseLine(line, tok, text);
  }
  Step st;
  std::string why;
  if (tok[0] == "run" || tok[0] == "ref" || tok[0] == "link" || tok[0] == "ignore") {
    return Fail(line, "a macro holds only steps, not '" + tok[0] + "'");
  }
  if (!ParseStep(tok, text, line, &st, &why)) {
    return Fail(line, why);
  }
  macro_.steps.push_back(st);
  return true;
}

/// Reads the file at path and parses it; a file that cannot be read is an error with line
/// 0.
bool ParseFile(const std::string& path, File* out, ParseError* error) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (f == nullptr) {
    error->file = path;
    error->line = 0;
    error->message = "cannot open the file";
    return false;
  }
  std::string text;
  char buf[4096];
  std::size_t n = 0;
  do {
    n = std::fread(buf, 1, sizeof buf, f);
    text.append(buf, n);
  } while (n == sizeof buf);
  std::fclose(f);
  return ParseText(text, path, out, error);
}

}  // namespace linkvec
