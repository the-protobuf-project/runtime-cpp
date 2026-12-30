// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/parser.cc parser.cc: blocks (case, macro, end), the
 * lines before the steps (ref, link, ignore) and the expansion of "run".
 * @ingroup link_tests */
#include "link/tests/vectors/parser/parser.h"

#include "link/tests/vectors/harness/links.h"
#include "link/tests/vectors/parser/parser_impl.h"

namespace linkvec {

/// Records the error at line and returns false.
bool Parser::Fail(int line, const std::string& message) {
  error_->file = path_;
  error_->line = line;
  error_->message = message;
  return false;
}

/// Checks the characters of a case or macro name and that no other block has it.
bool Parser::UniqueName(int line, const std::string& name) {
  if (name.empty()) {
    return Fail(line, "missing name");
  }
  for (const char c : name) {
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
      return Fail(line,
                  "name '" + name + "': only lower case letters, digits and underscore");
    }
  }
  const auto it = names_.find(name);
  if (it != names_.end()) {
    return Fail(line,
                "name '" + name + "' already used at line " + std::to_string(it->second));
  }
  names_[name] = line;
  return true;
}

/// Opens a block on "case NAME" or "macro NAME" outside a block.
bool Parser::Open(int line, const std::vector<std::string>& tok) {
  if (tok.size() != 2 || (tok[0] != "case" && tok[0] != "macro")) {
    return Fail(line, "expected 'case NAME' or 'macro NAME', got '" + tok[0] + "'");
  }
  if (!UniqueName(line, tok[1])) {
    return false;
  }
  if (tok[0] == "case") {
    in_case_ = true;
    case_ = Case();
    case_.name = tok[1];
    case_.line = line;
    link_seen_ = false;
  } else {
    in_macro_ = true;
    macro_ = Macro();
    macro_.line = line;
    macro_name_ = tok[1];
  }
  return true;
}

/// Closes the macro or case on "end" and checks it.
bool Parser::Close(int line) {
  if (in_macro_) {
    macros_[macro_name_] = macro_;
    in_macro_ = false;
    return true;
  }
  std::string why;
  if (!CheckLinkKeys(case_.link, &why)) {
    return Fail(case_.line, "case " + case_.name + ": " + why);
  }
  for (const Step& s : case_.steps) {
    if (s.op >= Op::kCrc) {
      case_.function = true;
    }
  }
  if (case_.function &&
      (case_.steps.size() != 1 || link_seen_ || !case_.ignored.empty())) {
    return Fail(case_.line,
                "case " + case_.name +
                    ": a function case has exactly one step and no link or ignore line");
  }
  case_.end_line = line;
  out_->cases.push_back(case_);
  in_case_ = false;
  return true;
}

// Replaces every "run NAME" of every case by the steps of the macro, which may be defined
// after the case.
bool Parser::Expand() {
  for (Case& c : out_->cases) {
    std::vector<Step> steps;
    for (const Step& s : c.steps) {
      if (s.op != Op::kRun) {
        steps.push_back(s);
        continue;
      }
      const auto it = macros_.find(s.pos);
      if (it == macros_.end()) {
        return Fail(s.line, "run: no macro named '" + s.pos + "'");
      }
      for (Step m : it->second.steps) {
        m.run_line = s.line;
        m.macro = s.pos;
        steps.push_back(m);
      }
    }
    c.steps = steps;
    if (c.function && c.steps.size() != 1) {
      return Fail(c.line, "case " + c.name + ": a function case has exactly one step");
    }
  }
  return true;
}

/// Parses all of text line by line; true when there was no error.
bool Parser::Run(const std::string& text) {
  int line = 0;
  std::size_t start = 0;
  while (start <= text.size()) {
    const std::size_t nl = text.find('\n', start);
    const std::size_t end = nl == std::string::npos ? text.size() : nl;
    ++line;
    if (!Line(line, text.substr(start, end - start))) {
      return false;
    }
    start = end + 1;
  }
  if (!header_) {
    return Fail(1, "empty file: the first line must be 'linkvec 1'");
  }
  if (in_case_ || in_macro_) {
    return Fail(in_case_ ? case_.line : macro_.line, "missing 'end'");
  }
  return Expand();
}

/// Parses text (the content of the file path) into *out; on the first error returns false
/// and fills *error.
bool ParseText(const std::string& text, const std::string& path, File* out,
               ParseError* error) {
  *out = File();
  out->path = path;
  Parser p(path, out, error);
  return p.Run(text);
}

}  // namespace linkvec
