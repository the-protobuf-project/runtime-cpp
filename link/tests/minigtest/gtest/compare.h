// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/minigtest/gtest/compare.h The checks behind EXPECT_EQ, EXPECT_LT,
 * EXPECT_TRUE and the others: each returns an AssertionResult that says what was found.
 * @ingroup link_tests */
#ifndef TPP_TESTS_MINIGTEST_GTEST_COMPARE_H_
#define TPP_TESTS_MINIGTEST_GTEST_COMPARE_H_

#include <cmath>
#include <cstring>
#include <string>
#include <type_traits>

#include "gtest/print.h"
#include "gtest/report.h"

namespace testing {
namespace internal {

/// The operator a is compared with b by: == for EQ.
struct OpEq {
  /// The operator as written.
  static constexpr const char* kText = "==";
  /// True when a == b.
  template <class A, class B> static bool Holds(const A& a, const B& b) {
    return a == b;
  }
};

/// The operator !=, for NE.
struct OpNe {
  /// The operator as written.
  static constexpr const char* kText = "!=";
  /// True when a != b.
  template <class A, class B> static bool Holds(const A& a, const B& b) {
    return a != b;
  }
};

/// The operator <, for LT.
struct OpLt {
  /// The operator as written.
  static constexpr const char* kText = "<";
  /// True when a < b.
  template <class A, class B> static bool Holds(const A& a, const B& b) {
    return a < b;
  }
};

/// The operator <=, for LE.
struct OpLe {
  /// The operator as written.
  static constexpr const char* kText = "<=";
  /// True when a <= b.
  template <class A, class B> static bool Holds(const A& a, const B& b) {
    return a <= b;
  }
};

/// The operator >, for GT.
struct OpGt {
  /// The operator as written.
  static constexpr const char* kText = ">";
  /// True when a > b.
  template <class A, class B> static bool Holds(const A& a, const B& b) {
    return a > b;
  }
};

/// The operator >=, for GE.
struct OpGe {
  /// The operator as written.
  static constexpr const char* kText = ">=";
  /// True when a >= b.
  template <class A, class B> static bool Holds(const A& a, const B& b) {
    return a >= b;
  }
};

/// Checks that a Op b holds; ae and be are the source texts of the operands.
template <class Op, class A, class B>
AssertionResult Compare(const char* ae, const char* be, const A& a, const B& b) {
  if (Op::Holds(a, b)) {
    return AssertionResult();
  }
  std::string text;
  if constexpr (std::is_same_v<Op, OpEq>) {
    text = std::string("Expected equality of these values:\n  ") + ae +
           "\n    Which is: " + Show(a) + "\n  " + be + "\n    Which is: " + Show(b);
  } else {
    text = std::string("Expected: (") + ae + ") " + Op::kText + " (" + be +
           "), actual: " + Show(a) + " vs " + Show(b);
  }
  return AssertionResult(text);
}

/// Checks that value is expected; text is the source text of the expression.
inline AssertionResult Boolean(bool value, const char* text, bool expected) {
  if (value == expected) {
    return AssertionResult();
  }
  return AssertionResult(std::string("Value of: ") + text +
                         "\n  Actual: " + (value ? "true" : "false") +
                         "\nExpected: " + (expected ? "true" : "false"));
}

/// Checks that two C strings are equal (same is true) or different (same is false); NULL
/// equals only NULL.
inline AssertionResult Strings(const char* ae, const char* be, const char* a,
                               const char* b, bool same) {
  const bool equal = (a == nullptr || b == nullptr) ? a == b : std::strcmp(a, b) == 0;
  if (equal == same) {
    return AssertionResult();
  }
  return AssertionResult(std::string("Expected: (") + ae + (same ? ") == (" : ") != (") +
                         be + "), actual: " + Show(a) + " vs " + Show(b));
}

/// Checks that |a - b| <= tolerance.
inline AssertionResult Near(const char* ae, const char* be, const char* te, double a,
                            double b, double tolerance) {
  if (std::fabs(a - b) <= tolerance) {
    return AssertionResult();
  }
  return AssertionResult(std::string("The difference between ") + ae + " and " + be +
                         " is " + std::to_string(std::fabs(a - b)) + ", which exceeds " +
                         te + ", where\n" + ae + " evaluates to " + std::to_string(a) +
                         ",\n" + be + " evaluates to " + std::to_string(b) + ", and\n" +
                         te + " evaluates to " + std::to_string(tolerance) + ".");
}

}  // namespace internal
}  // namespace testing

#endif  // TPP_TESTS_MINIGTEST_GTEST_COMPARE_H_
