// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/minigtest/gtest/report.h Where a failed assertion goes: the state of
 * the running test, the helper behind the macros, and SCOPED_TRACE. @ingroup link_tests
 */
#ifndef TPP_TESTS_MINIGTEST_GTEST_REPORT_H_
#define TPP_TESTS_MINIGTEST_GTEST_REPORT_H_

#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "gtest/message.h"

namespace testing {
namespace internal {

/// What an assertion reports.
enum class Kind {
  /// EXPECT_*: the test goes on.
  kNonFatal,
  /// ASSERT_*: the test function returns.
  kFatal,
  /// GTEST_SKIP: the test function returns and the test counts as skipped.
  kSkip
};

/// What happened in the test that is running.
struct Outcome {
  /// The number of failed checks.
  int failures = 0;
  /// True when the test called GTEST_SKIP.
  bool skipped = false;
  /// The open SCOPED_TRACE texts, innermost last.
  std::vector<std::string> traces;
};

/// The outcome of the running test; the runner resets it before each test.
inline Outcome& Current() {
  static Outcome outcome;
  return outcome;
}

/// Turns the message streamed after an assertion into a report: the macros write
/// AssertHelper(...) = Message() << ...
class AssertHelper {
 public:
  /// Prepares a report of kind for file and line; summary says what was checked.
  AssertHelper(const char* file, int line, std::string summary, Kind kind)
      : file_(file), line_(line), summary_(std::move(summary)), kind_(kind) {}
  /// Prints the report, with the streamed text and the open traces, and counts it.
  void operator=(const Message& message) const {
    const bool skip = kind_ == Kind::kSkip;
    std::printf("%s:%d: %s\n", file_, line_, skip ? "Skipped" : "Failure");
    if (!summary_.empty()) {
      std::printf("%s\n", summary_.c_str());
    }
    if (!message.str().empty()) {
      std::printf("%s\n", message.str().c_str());
    }
    for (const std::string& trace : Current().traces) {
      std::printf("  trace: %s\n", trace.c_str());
    }
    std::fflush(stdout);
    if (skip) {
      Current().skipped = true;
    } else {
      ++Current().failures;
    }
  }

 private:
  /// The source file of the assertion.
  const char* file_;
  /// The line of the assertion.
  int line_;
  /// What was checked and what was found.
  std::string summary_;
  /// What the report does to the test.
  Kind kind_;
};

/// The result of a check: passed, or the text that says what failed. True when it passed.
class AssertionResult {
 public:
  /// A passed check.
  AssertionResult() = default;
  /// A failed check that is described by text.
  explicit AssertionResult(std::string text) : ok_(false), text_(std::move(text)) {}
  /// True when the check passed.
  explicit operator bool() const {
    return ok_;
  }
  /// What failed; empty for a passed check.
  const std::string& message() const {
    return text_;
  }

 private:
  /// True when the check passed.
  bool ok_ = true;
  /// What failed.
  std::string text_;
};

/// SCOPED_TRACE: adds a line to every report made while it lives.
class ScopedTrace {
 public:
  /// Opens a trace for the source position and message.
  ScopedTrace(const char* file, int line, const std::string& message) {
    Current().traces.push_back(std::string(file) + ":" + std::to_string(line) + ": " +
                               message);
  }
  /// Closes the trace.
  ~ScopedTrace() {
    Current().traces.pop_back();
  }
  /// Not copyable.
  ScopedTrace(const ScopedTrace&) = delete;
  /// Not assignable.
  ScopedTrace& operator=(const ScopedTrace&) = delete;
};

}  // namespace internal
}  // namespace testing

#endif  // TPP_TESTS_MINIGTEST_GTEST_REPORT_H_
