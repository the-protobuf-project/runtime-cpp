// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/stream/stream_fuzz.cc The libFuzzer entry point of the stream frame
 * decoder (see stream_check.h). @ingroup link_fuzz */
#include <cstddef>
#include <cstdint>

#include "link/fuzz/stream/stream_check.h"

/** Runs the stream checks on one input; the return value is always 0. */
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  tpp_fuzz::CheckStream(data, size);
  return 0;
}
