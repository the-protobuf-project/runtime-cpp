// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/mqtt/mqtt_fuzz.cc The libFuzzer entry point of the MQTT 5 codec (see
 * mqtt_check.h). @ingroup link_fuzz */
#include <cstddef>
#include <cstdint>

#include "link/fuzz/mqtt/mqtt_check.h"

/** Runs the MQTT checks on one input; the return value is always 0. */
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  tpp_fuzz::CheckMqtt(data, size);
  return 0;
}
