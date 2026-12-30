// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/pico2w/examples/bluetooth/main.cpp The pico2w board,
 * Bluetooth: the thermometer device of link/examples/thermometer (the source that the
 * host program and the ESP32-S3 example run too) over bluetooth::Connect, which starts
 * BTstack and the radio and advertises a name, and the loop of api.md section 7.1 (pump,
 * then wait until the time that pump gave back) in a FreeRTOS task. Optional target
 * tpp_link_btstack: BTstack's own licence forbids commercial use without an agreement
 * with its authors, and the Pico SDK's licence for the radio allows it on Pico W family
 * boards only. A build test: it compiles and links for the Pico 2 W and has never run on
 * a board. @ingroup link_boards */
#include <cstdint>
#include <cstdio>

#include "FreeRTOS.h"
#include "task.h"

#include "link/drivers/bluetooth/bluetooth.hpp"
#include "link/examples/thermometer/device.hpp"

static_assert(__cplusplus >= 202002L, "the C++ layer of Link is C++20");

namespace {

constexpr std::uint32_t kStackWords = 2048;
constinit tpp::link::bluetooth::Memory<244>
    g_bluetooth;  // the binding's bytes: before the Storage, which ends first (244:
                  // TPP_LINK_BT_MAX_UNIT)
constinit tpp::link::Storage<thermometer::kLimits> g_storage;
StackType_t g_stack[kStackWords];
StaticTask_t g_task;

/// The task of the Bluetooth link: opens it as "pico2w-link" and runs the thermometer on
/// it.
void LinkTask(void*) {
  auto made = tpp::link::bluetooth::Connect(g_storage, g_bluetooth, "pico2w-link",
                                            thermometer::kConfig);
  if (!made) {
    std::printf("link: connect failed: %d\n", static_cast<int>(made.status().value()));
    vTaskDelete(nullptr);
  }
  thermometer::Device device(made.value());
  if (device.Start()) {
    device.Run();  // pump, then wait until the time that pump gave back; for ever
  }
  vTaskDelete(nullptr);
}

}  // namespace

/// Starts the task of the link and the scheduler; it never returns.
int main() {
  xTaskCreateStatic(LinkTask, "link-bt", kStackWords, nullptr, 2, g_stack, &g_task);
  vTaskStartScheduler();
  for (;;) {}
}
