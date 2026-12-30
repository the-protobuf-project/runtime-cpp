// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/api/entry_rig.h The helpers of entry_test.cc: the states it names and
 * the arguments of a publish, a call and a ping. @ingroup link_tests */
#ifndef TPP_LINK_TESTS_API_ENTRY_RIG_H_
#define TPP_LINK_TESTS_API_ENTRY_RIG_H_

#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"
#include "tpp/link.h"
#include "tpp/link/core/state.h"

using tpp_test::Link;  ///< The link of the tests.

constexpr std::uint32_t kClosed = TPP_LINK_STATE_CLOSED;  ///< The state CLOSED.
constexpr std::uint32_t kHello = TPP_LINK_STATE_HELLO;    ///< The state HELLO.

/// The arguments of a publish on channel 1. @return the arguments
inline tpp_link_publish_args Publish() {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 1;
  a.id = 32;
  return a;
}

/// The arguments of a call on channel 1. @return the arguments
inline tpp_link_call_args Call() {
  tpp_link_call_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 2;
  a.id = 33;
  a.deadline_ms = 1000;
  return a;
}

// api.md section 2 and functions.h: the loop functions are implemented. A CLOSED link
// receives and drops, ticks, and sends nothing.

#endif  // TPP_LINK_TESTS_API_ENTRY_RIG_H_
