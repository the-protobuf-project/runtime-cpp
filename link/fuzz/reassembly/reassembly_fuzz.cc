// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_fuzz.cc The libFuzzer entry point of the message
 * reassembly target (see reassembly_check.h). @ingroup link_fuzz */
#include <cstddef>
#include <cstdint>

#include "link/fuzz/reassembly/reassembly_check.h"

/** Runs the reassembly checks on one input; the return value is always 0. */
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  tpp_fuzz::CheckReassembly(data, size);
  return 0;
}
