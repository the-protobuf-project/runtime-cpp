// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/esp32s3/examples/cpp/main/main.cpp The esp32s3 board, C++:
 * udp::Connect and serial::Connect, and the application loop of api.md section 7.1 (pump,
 * then wait until the time pump gave back). It is a build test: it compiles and links for
 * the ESP32-S3 and has never run on a device. The UDP link runs in app_main, the serial
 * link in a task of its own, because a link belongs to the task that waits for it. The
 * memory is static and constant-initialised; Link allocates nothing. @ingroup link_boards
 */
#include <cstdint>
#include <cstdio>

#include "board.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "link/drivers/serial/serial.hpp"
#include "link/drivers/udp/udp.hpp"
#include "link/platforms/os/os.h"
#include "tpp/link.hpp"

static_assert(__cplusplus >= 202002L, "the C++ layer of Link is C++20");

namespace {

using namespace tpp::link;

constexpr Limits kUdpLimits{
    .max_packet = 244, .mtu = TPP_HOST_UDP_MTU, .max_message = 64};
constexpr Limits kSerialLimits{.max_packet = 244,
                               .mtu = TPP_HOST_PTY_DEFAULT_MTU,
                               .max_message = 64,
                               .stream = true};  // a UART is a byte stream
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};
constinit Storage<kUdpLimits> g_udp;
constinit Storage<kSerialLimits> g_serial;

constexpr std::uint32_t kStackBytes = 6144;
StackType_t g_stack[kStackBytes];
StaticTask_t g_task;

// The loop that is the same on every board: pump moves the bytes and says when to come
// back, wait sleeps until bytes may be there or that time.
void Run(const Connection& c) {
  while (c.open()) {
    const std::uint64_t next = c.pump(tpp_os_now_ms());
    c.wait(next);
  }
}

/// The task of the serial link: opens it on uart1 and runs the thermometer on it.
void SerialTask(void*) {
  auto made =
      serial::Connect(g_serial, "uart1", kConfig);  // "uart1": the row of tpp_board_uarts
                                                    // that Kconfig lists (TPP_LINK_UART1)
  if (made) {
    Run(made.value());
  } else {
    std::printf("serial::Connect failed: %d\n", static_cast<int>(made.status().value()));
  }
  vTaskDelete(nullptr);
}

}  // namespace

/// The entry point of ESP-IDF: starts the serial task and runs a UDP link.
extern "C" void app_main(void) {
  tpp_board_entropy_enable();  // no radio here: the entropy source of the SAR ADC, so
                               // that the nonce of the board answers
  xTaskCreateStatic(SerialTask, "link-serial", kStackBytes, nullptr, 5, g_stack, &g_task);
  auto made =
      udp::Connect(g_udp, "192.0.2.9:4001", kConfig, udp::Options{.bind_port = 4000});
  if (!made) {
    std::printf("udp::Connect failed: %d\n", static_cast<int>(made.status().value()));
    return;
  }
  Run(made.value());
}
