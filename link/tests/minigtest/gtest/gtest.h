// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/minigtest/gtest/gtest.h A small stand-in for the parts of googletest
 * that the tests use, so that the CMake build runs them with no dependency. Bazel builds
 * use the real googletest. Supports TEST, TEST_F, TEST_P with INSTANTIATE_TEST_SUITE_P
 * and Values, EXPECT_* and ASSERT_* (TRUE, FALSE, EQ, NE, LT, LE, GT, GE, STREQ, STRNE,
 * NEAR) with a streamed message, ADD_FAILURE, FAIL, SUCCEED, GTEST_SKIP and SCOPED_TRACE.
 * A failure prints the expressions and the values. Not supported: death tests, mocks,
 * typed tests, test filters, XML output. @ingroup link_tests */
#ifndef TPP_TESTS_MINIGTEST_GTEST_GTEST_H_
#define TPP_TESTS_MINIGTEST_GTEST_GTEST_H_

#include "gtest/assert.h"
#include "gtest/param.h"
#include "gtest/test.h"

#endif  // TPP_TESTS_MINIGTEST_GTEST_GTEST_H_
