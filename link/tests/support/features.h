// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/support/features.h Skips that follow the build options
 * TPP_LINK_CALLS, TPP_LINK_STREAM and TPP_LINK_STREAMING
 * (link/include/tpp/link/core/state.h): with an option 0 the core leaves the feature out
 * and its public functions return TPP_LINK_E_UNSUPPORTED, so a test case that needs it
 * cannot pass. Every other case of a test stays active. A test file that is only about
 * one feature is left out of the build instead (needs_features in link/bazel/defs.bzl,
 * "if(TPP_LINK_...)" in CMake). @ingroup link_tests */
#ifndef TPP_TESTS_FEATURES_H_
#define TPP_TESTS_FEATURES_H_

#include "gtest/gtest.h"
#include "tpp/link.h"
#include "tpp/link/core/options.h"

#ifndef TPP_LINK_CALLS
#error "TPP_LINK_CALLS is set by the tpp_link_state target: depend on it"
#endif
#ifndef TPP_LINK_STREAM
#error "TPP_LINK_STREAM is set by the tpp_link_state target: depend on it"
#endif
#ifndef TPP_LINK_STREAMING
#error "TPP_LINK_STREAMING is set by the tpp_link_state target: depend on it"
#endif

namespace tpp_test {

/// True when the core keeps calls (TPP_LINK_CALLS=1).
constexpr bool kCallsBuilt = TPP_LINK_CALLS != 0;
/// True when the core has the stream binding (TPP_LINK_STREAM=1).
constexpr bool kStreamBuilt = TPP_LINK_STREAM != 0;
/// True when the core has streaming calls (TPP_LINK_STREAMING=1; it is 0 whenever calls
/// are built out).
constexpr bool kStreamingBuilt = TPP_LINK_STREAMING != 0;

}  // namespace tpp_test

/// For a test case that needs calls: skips it with a message when they are built out. Use
/// as the first statement.
// clang-format off
#define TPP_SKIP_WITHOUT_CALLS() if (!::tpp_test::kCallsBuilt) GTEST_SKIP() << "built with TPP_LINK_CALLS=0"
// clang-format on

/// For a test case that is about a feature being built out: skips it with a message when
/// the calls are built in. Use as the first statement.
// clang-format off
#define TPP_SKIP_WITH_CALLS() if (::tpp_test::kCallsBuilt) GTEST_SKIP() << "built with TPP_LINK_CALLS=1"
// clang-format on

/// For a test case that needs the stream binding: skips it with a message when it is
/// built out. Use as the first statement.
// clang-format off
#define TPP_SKIP_WITHOUT_STREAM() if (!::tpp_test::kStreamBuilt) GTEST_SKIP() << "built with TPP_LINK_STREAM=0"
// clang-format on

/// For a test case that needs streaming calls: skips it with a message when they are
/// built out. Use as the first statement.
// clang-format off
#define TPP_SKIP_WITHOUT_STREAMING() if (!::tpp_test::kStreamingBuilt) GTEST_SKIP() << "built with TPP_LINK_STREAMING=0"
// clang-format on

/// For a test case that is about streaming being built out: skips it with a message when
/// streaming is built in. Use as the first statement.
// clang-format off
#define TPP_SKIP_WITH_STREAMING() if (::tpp_test::kStreamingBuilt) GTEST_SKIP() << "built with TPP_LINK_STREAMING=1"
// clang-format on

#endif  // TPP_TESTS_FEATURES_H_
