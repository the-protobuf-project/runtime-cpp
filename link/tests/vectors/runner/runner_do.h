// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/runner_do.h runner_do.h: the constants and helpers
 * that the doing steps of runner_do.cc and runner_send.cc share. @ingroup link_tests */
#ifndef TPP_TESTS_VEC_RUNNER_DO_H_
#define TPP_TESTS_VEC_RUNNER_DO_H_

#include <cstddef>
#include <cstdint>

#include "link/tests/vectors/parser/names.h"
#include "link/tests/vectors/runner/runner.h"

namespace linkvec {
namespace runner_do {

/// Bytes after the buffer given to poll_send, which must stay untouched.
inline constexpr std::size_t kGuard = 16;
/// The byte the guard is filled with.
inline constexpr std::uint8_t kFill = 0xA5;
/// The pointer given for an empty payload: never NULL, never read.
inline constexpr std::uint8_t kNoBytes[1] = {0};

/// The data of b, or a valid pointer when it is empty.
inline const std::uint8_t* Ptr(const Bytes& b) {
  return b.empty() ? kNoBytes : b.data();
}

/// The result the step expects, from the handler names for a handler step.
inline std::int32_t Want(const Step& s) {
  std::int32_t v = 0;
  const bool handler = s.op == Op::kOnMessage || s.op == Op::kOnRequest;
  return (handler ? LookupHandlerResult(s.result, &v) : LookupResult(s.result, &v)) ? v
                                                                                    : 0;
}

/// Link result callback: hands it to the Runner.
inline void ResultThunk(void* user, const tpp_link_result* r) {
  static_cast<Runner*>(user)->OnResult(r);
}

}  // namespace runner_do
}  // namespace linkvec

#endif  // TPP_TESTS_VEC_RUNNER_DO_H_
