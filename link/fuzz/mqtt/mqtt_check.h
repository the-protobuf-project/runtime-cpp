// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/mqtt/mqtt_check.h
 * The checks of the fuzz target of the MQTT 5 codec (link/platforms/stacks/mqtt/client):
 * what a broker sends, what a client sends, the variable byte integer and a stream cut at
 * any place. The first byte of an input chooses the check. Test code.
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_MQTT_CHECK_H_
#define TPP_FUZZ_MQTT_CHECK_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "link/fuzz/common/fuzz_util.h"

namespace tpp_fuzz {

/** Runs the check that data[0] chooses on the rest; any broken invariant is a finding
 * (TPP_FUZZ_CHECK), a sanitizer report is another. */
void CheckMqtt(const std::uint8_t* data, std::size_t size);

/** The seed inputs of the MQTT target: one or more of each packet, as (name, bytes), each
 * with its check byte first. */
std::vector<std::pair<std::string, Bytes>> MqttSeeds();

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_MQTT_CHECK_H_
