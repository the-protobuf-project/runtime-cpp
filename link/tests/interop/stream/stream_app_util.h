// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/stream/stream_app_util.h The constants and the number helper
 * that stream_app.cc and stream_app_events.cc share. @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_STREAM_APP_UTIL_H_
#define TPP_HOST_INTEROP_STREAM_APP_UTIL_H_

#include <cstdint>
#include <string>

#include "link/tests/interop/peer/lp.h"

namespace tpp_interop {
namespace stream_app {
/// The deadline of every call (virtual ms), and how much longer than that a call may stay
/// open before the run calls it stuck.
constexpr std::uint32_t kDeadlineMs = 1500000, kStuckMarginMs = 20000;
/// The first call id of the methods: id 32 + shape on channel 1 + shape (each shape has a
/// channel of its own, so that a stream never waits for the position of another).
constexpr std::uint32_t kFirstId = 32;
/// The call statuses of spec.md section 7.5 that the run accepts by name, besides OK.
constexpr std::uint32_t kDeadlineExceeded = 4, kResourceExhausted = 8, kUnavailable = 14;

/// A number out of a word, 0 when it is none.
inline std::uint32_t Num(const std::string& s) {
  std::uint64_t v = 0;
  return ParseU64(s, &v) ? static_cast<std::uint32_t>(v) : 0U;
}
}  // namespace stream_app
}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_STREAM_APP_UTIL_H_
