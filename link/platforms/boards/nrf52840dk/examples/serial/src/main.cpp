// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/nrf52840dk/examples/serial/src/main.cpp The board
 * nrf52840dk, serial, C++: serial::Connect over uart1 and the application loop of api.md
 * section 7.1 (pump, then wait until the time pump gave back). It is a build test: it
 * compiles and links for the nRF52840 DK and has never run on a board. The memory is
 * static and constant-initialised; Link allocates nothing. @ingroup link_boards */
#include <cstdint>

#include <zephyr/kernel.h>

#include "link/drivers/serial/serial.hpp"
#include "link/platforms/os/os.h"
#include "tpp/link.hpp"

static_assert(__cplusplus >= 202002L, "the C++ layer of Link is C++20");

namespace {

using namespace tpp::link;

constexpr Limits kLimits{.max_packet = 244,
                         .mtu = TPP_HOST_PTY_DEFAULT_MTU,
                         .max_message = 64,
                         .stream = true};  // a UART is a byte stream
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};
constinit Storage<kLimits> g_serial;

}  // namespace

/// Opens a serial link on uart1 and pumps it while it is open.
int main() {
  auto made = serial::Connect(g_serial, "uart1",
                              kConfig);  // "uart1": the node label uart1 of the
                                         // devicetree, enabled by app.overlay
  if (!made) {
    printk("serial::Connect failed: %d\n", static_cast<int>(made.status().value()));
    return 0;
  }
  const Connection& c = made.value();
  while (c.open()) {
    const std::uint64_t next = c.pump(tpp_os_now_ms());
    c.wait(next);
  }
  return 0;
}
