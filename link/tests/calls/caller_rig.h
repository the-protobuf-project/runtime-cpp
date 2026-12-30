// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/caller_rig.h The helpers of caller_test.cc: the body of its
 * calls and the final ACK of a channel as hex. @ingroup link_tests */
#ifndef TPP_LINK_TESTS_CALLS_CALLER_RIG_H_
#define TPP_LINK_TESTS_CALLS_CALLER_RIG_H_

#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"
#include "tpp/link/core/state.h"

namespace tpp_test {

const Bytes kBody = {0x08, 0xD0, 0x0F};  ///< The payload of every call.

/// A final ACK of channel ch with status and seq (both below 16 and 256).
inline std::string Ack(std::uint32_t ch, std::uint32_t status, std::uint32_t seq) {
  static const char* d = "0123456789ABCDEF";
  std::string s = "20";
  s += d[ch];
  s += d[status];
  s += d[(seq >> 4) & 15U];
  s += d[seq & 15U];
  return s;
}

}  // namespace tpp_test

#endif  // TPP_LINK_TESTS_CALLS_CALLER_RIG_H_
