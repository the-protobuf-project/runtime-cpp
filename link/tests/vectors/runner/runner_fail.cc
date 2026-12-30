// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/runner_fail.cc runner_fail.cc: the failure bookkeeping
 * of a link case: the first failure, the check of a C result, the copy of a callback
 * payload and the unconsumed callbacks. @ingroup link_tests */
#include "link/tests/vectors/parser/names.h"
#include "link/tests/vectors/runner/runner.h"

namespace linkvec {
namespace {

// The recorded results are the C function names in failure messages: a result as RESULT
// name and number.
std::string Result(std::int32_t v) {
  return ResultName(v) + "(" + std::to_string(v) + ")";
}

}  // namespace

/// Records the first failure at line.
void Runner::FailAt(int line, const std::string& message) {
  if (failed_) {
    return;
  }
  failed_ = true;
  failure_.file = path_;
  failure_.name = case_.name;
  failure_.line = line;
  failure_.message = message;
  if (current_ != nullptr) {
    failure_.step = current_->text;
    failure_.via = current_->macro.empty()
                       ? ""
                       : "macro " + current_->macro + " run at line " +
                             std::to_string(current_->run_line);
  }
}

/// Records the first failure at the line of the current step (or of "end" when no step
/// runs).
void Runner::Fail(const std::string& message) {
  FailAt(current_ != nullptr ? current_->line : case_.end_line, message);
}

/// True when actual is expected; else records a failure that names what (a C function)
/// and both results.
bool Runner::Expect(std::int32_t actual, std::int32_t expected, const char* what) {
  if (actual == expected) {
    return true;
  }
  Fail(std::string(what) + ": expected " + Result(expected) + ", actual " +
       Result(actual));
  return false;
}

/// Copies len bytes of a callback payload into *out; false (and a failure) for a NULL
/// pointer or an absurd length.
bool Runner::CopyPayload(const std::uint8_t* p, std::uint32_t len, const char* what,
                         Bytes* out) {
  out->clear();
  if (len == 0) {
    return true;
  }
  if (p == nullptr || len > (1u << 20)) {
    Fail(std::string(what) + ": payload_len " + std::to_string(len) +
         (p == nullptr ? " with a NULL payload" : " is not plausible"));
    return false;
  }
  out->assign(p, p + len);
  return true;
}

/// Fails when callbacks are left in the record; line and before say where and before
/// which step.
void Runner::CheckEmpty(int line, const std::string& before) {
  if (records_.empty() || failed_) {
    return;
  }
  std::string list;
  for (const Record& r : records_) {
    list += (list.empty() ? "" : "; ") + r.Describe();
  }
  FailAt(line, "callbacks not consumed by a 'got' before " +
                   (before == "end" ? std::string("end") : "'" + before + "'") + ": " +
                   list);
}

}  // namespace linkvec
