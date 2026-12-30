// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/minigtest/gtest/assert.h The assertion macros: EXPECT_* records a
 * failure and goes on, ASSERT_* also returns from the test function, and both take a
 * streamed message (ASSERT_EQ(a, b) << "text"). Also ADD_FAILURE, FAIL, SUCCEED,
 * GTEST_SKIP and SCOPED_TRACE. @ingroup link_tests */
#ifndef TPP_TESTS_MINIGTEST_GTEST_ASSERT_H_
#define TPP_TESTS_MINIGTEST_GTEST_ASSERT_H_

#include <string>

#include "gtest/compare.h"
#include "gtest/message.h"
#include "gtest/report.h"

#if defined(__GNUC__) && !defined(__clang__)
// GCC asks for braces around a check that stands alone after an if, although the switch
// in TPP_MG_REPORT and TPP_MG_CHECK settles the else.
#pragma GCC diagnostic ignored "-Wdangling-else"
#endif

/// Joins two tokens after expanding them.
#define TPP_MG_JOIN2(a, b) a##b
/// Joins two tokens after expanding them (so that __LINE__ works).
#define TPP_MG_JOIN(a, b) TPP_MG_JOIN2(a, b)

/// A report of kind with a streamed message after it; ret is empty or return. The switch
/// keeps an else of the caller from binding to it.
#define TPP_MG_REPORT(ret, text, kind)  \
  ret::testing::internal::AssertHelper( \
      __FILE__, __LINE__, text, ::testing::internal::Kind::kind) = ::testing::Message()

/// Runs the check expr (an AssertionResult); when it fails, reports it with the streamed
/// message.
// clang-format off
#define TPP_MG_CHECK(expr, ret, kind) switch (0) case 0: default: if (const ::testing::internal::AssertionResult tpp_mg_ar = (expr)) ; else TPP_MG_REPORT(ret, tpp_mg_ar.message(), kind)
// clang-format on

/// A comparison of a and b by the operator Op.
#define TPP_MG_CMP(Op, a, b, ret, kind)                                                 \
  TPP_MG_CHECK(::testing::internal::Compare<::testing::internal::Op>(#a, #b, (a), (b)), \
               ret, kind)

/// Records a failure when c is false.
#define EXPECT_TRUE(c) \
  TPP_MG_CHECK(::testing::internal::Boolean(static_cast<bool>(c), #c, true), , kNonFatal)
/// Records a failure when c is true.
#define EXPECT_FALSE(c) \
  TPP_MG_CHECK(::testing::internal::Boolean(static_cast<bool>(c), #c, false), , kNonFatal)
/// Records a failure when a != b.
#define EXPECT_EQ(a, b) TPP_MG_CMP(OpEq, a, b, , kNonFatal)
/// Records a failure when a == b.
#define EXPECT_NE(a, b) TPP_MG_CMP(OpNe, a, b, , kNonFatal)
/// Records a failure unless a < b.
#define EXPECT_LT(a, b) TPP_MG_CMP(OpLt, a, b, , kNonFatal)
/// Records a failure unless a <= b.
#define EXPECT_LE(a, b) TPP_MG_CMP(OpLe, a, b, , kNonFatal)
/// Records a failure unless a > b.
#define EXPECT_GT(a, b) TPP_MG_CMP(OpGt, a, b, , kNonFatal)
/// Records a failure unless a >= b.
#define EXPECT_GE(a, b) TPP_MG_CMP(OpGe, a, b, , kNonFatal)
/// Records a failure when the C strings a and b differ.
#define EXPECT_STREQ(a, b) \
  TPP_MG_CHECK(::testing::internal::Strings(#a, #b, (a), (b), true), , kNonFatal)
/// Records a failure when the C strings a and b are equal.
#define EXPECT_STRNE(a, b) \
  TPP_MG_CHECK(::testing::internal::Strings(#a, #b, (a), (b), false), , kNonFatal)
/// Records a failure when a and b differ by more than tol.
#define EXPECT_NEAR(a, b, tol) \
  TPP_MG_CHECK(::testing::internal::Near(#a, #b, #tol, (a), (b), (tol)), , kNonFatal)

/// Records a failure and returns when c is false.
#define ASSERT_TRUE(c)                                                               \
  TPP_MG_CHECK(::testing::internal::Boolean(static_cast<bool>(c), #c, true), return, \
               kFatal)
/// Records a failure and returns when c is true.
#define ASSERT_FALSE(c)                                                               \
  TPP_MG_CHECK(::testing::internal::Boolean(static_cast<bool>(c), #c, false), return, \
               kFatal)
/// Records a failure and returns when a != b.
#define ASSERT_EQ(a, b) TPP_MG_CMP(OpEq, a, b, return, kFatal)
/// Records a failure and returns when a == b.
#define ASSERT_NE(a, b) TPP_MG_CMP(OpNe, a, b, return, kFatal)
/// Records a failure and returns unless a < b.
#define ASSERT_LT(a, b) TPP_MG_CMP(OpLt, a, b, return, kFatal)
/// Records a failure and returns unless a <= b.
#define ASSERT_LE(a, b) TPP_MG_CMP(OpLe, a, b, return, kFatal)
/// Records a failure and returns unless a > b.
#define ASSERT_GT(a, b) TPP_MG_CMP(OpGt, a, b, return, kFatal)
/// Records a failure and returns unless a >= b.
#define ASSERT_GE(a, b) TPP_MG_CMP(OpGe, a, b, return, kFatal)
/// Records a failure and returns when the C strings a and b differ.
#define ASSERT_STREQ(a, b) \
  TPP_MG_CHECK(::testing::internal::Strings(#a, #b, (a), (b), true), return, kFatal)
/// Records a failure and returns when the C strings a and b are equal.
#define ASSERT_STRNE(a, b) \
  TPP_MG_CHECK(::testing::internal::Strings(#a, #b, (a), (b), false), return, kFatal)
/// Records a failure and returns when a and b differ by more than tol.
#define ASSERT_NEAR(a, b, tol) \
  TPP_MG_CHECK(::testing::internal::Near(#a, #b, #tol, (a), (b), (tol)), return, kFatal)

/// Records a failure and goes on.
#define ADD_FAILURE() TPP_MG_REPORT(, "Failed", kNonFatal)
/// Records a failure and returns.
#define GTEST_FAIL() TPP_MG_REPORT(return, "Failed", kFatal)
/// Marks the test as skipped and returns; text may be streamed after it.
#define GTEST_SKIP() TPP_MG_REPORT(return, "", kSkip)
/// Does nothing; text may be streamed after it.
#define SUCCEED() ::testing::Message()
/// Adds text to the report of every failure until the end of the scope.
#define SCOPED_TRACE(text)                                               \
  ::testing::internal::ScopedTrace TPP_MG_JOIN(tpp_mg_trace_, __LINE__)( \
      __FILE__, __LINE__, (::testing::Message() << text).str())

#ifndef GTEST_DONT_DEFINE_FAIL
/// Records a failure and returns.
#define FAIL() GTEST_FAIL()
#endif

#endif  // TPP_TESTS_MINIGTEST_GTEST_ASSERT_H_
