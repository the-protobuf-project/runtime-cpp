// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/packet/packet_fuzz.cc The libFuzzer entry point of the packet decoder
 * (see packet_check.h). @ingroup link_fuzz */
#include <cstddef>
#include <cstdint>

#include "link/fuzz/packet/packet_check.h"

/** Runs the packet checks on one input; the return value is always 0. */
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  tpp_fuzz::CheckPacket(data, size);
  return 0;
}
