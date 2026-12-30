// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/examples/stall/stall_device.cc The thermometer device over MQTT for the measurement of link#22 (the Go harness of runtime-go, mqtt/stall_test.go, starts it as STALL_CDEV): the application of
 * examples/thermometer/device.hpp, the very source of the board, over Link's own MQTT client, in the loop of a board: wait until the time that the step gave back.
 *   stall_device device BROKER:PORT DEVICE_ID [SECONDS [ignored...]]      (SECONDS defaults to 300; the harness also passes the period, which the app's call sets)
 * It prints "device: interval is now N ms" for each call served, and ends after SECONDS. @ingroup link_examples */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "link/drivers/mqtt/mqtt.hpp"
#include "link/examples/thermometer/device.hpp"
#include "link/platforms/os/os.h"
#include "link/platforms/stacks/mqtt/client/client.h"

namespace {

using namespace tpp::link;
using namespace thermometer;

constinit Storage<kLimits> g_storage;                                       ///< The link of the device.
constinit tpp_mqtt_client g_client = {};                                    ///< The client of the broker.
constinit std::uint8_t g_buffer[TPP_MQTT_CLIENT_BUFFER(kLimits.mtu)] = {};  ///< Its buffer.
constinit mqtt::Device<kLimits.mtu> g_memory;                               ///< The memory of the device end.
tpp_mqtt_ops g_ops = {};                                                    ///< The table of the client.

}  // namespace

/** The program: see the top of this file. */
int main(int argc, char* const* argv) {
  if (argc < 4 || std::strcmp(argv[1], "device") != 0) {
    std::puts("usage: stall_device device BROKER:PORT DEVICE_ID [SECONDS]");
    return 2;
  }
  const std::uint64_t seconds = argc > 4 ? std::strtoull(argv[4], nullptr, 10) : 300;
  if (tpp_mqtt_client_init(&g_client, g_buffer, sizeof g_buffer, nullptr, &g_ops) != TPP_LINK_OK) {
    return 1;
  }
  auto made = mqtt::Connect(g_storage, g_memory, g_ops, argv[3], kConfig, {.broker = argv[2]});
  if (!made) {
    std::printf("connect failed: %d\n", static_cast<int>(made.status().value()));
    return 1;
  }
  Device device(made.value());
  const bool started = device.Start() == Status::Ok;
  const std::uint64_t end = tpp_os_now_ms() + seconds * 1000;
  for (std::uint64_t now = tpp_os_now_ms(); started && now < end; now = tpp_os_now_ms()) {
    made.value().wait(std::min(device.Step(now), end));
  }
  made.value().close();  // while the application that the link speaks to is alive
  return started ? 0 : 1;
}
