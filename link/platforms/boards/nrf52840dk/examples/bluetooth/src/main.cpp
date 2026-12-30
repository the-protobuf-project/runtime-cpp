// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/nrf52840dk/examples/bluetooth/src/main.cpp The board
 * nrf52840dk, Bluetooth, C++: bluetooth::Connect and the application loop of api.md
 * section 7.1 (pump, then wait), and udp::Connect, which builds on this board and answers
 * Unsupported (it has no sockets port). It is a build test: it compiles and links for the
 * nRF52840 DK and has never run on a board. @ingroup link_boards */
#include <cstdint>

#include <zephyr/kernel.h>

#include "link/drivers/bluetooth/bluetooth.hpp"
#include "link/drivers/udp/udp.hpp"
#include "link/platforms/os/os.h"
#include "tpp/link.hpp"

static_assert(__cplusplus >= 202002L, "the C++ layer of Link is C++20");

namespace {

using namespace tpp::link;

constexpr Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64};
constexpr Limits kUdpLimits{
    .max_packet = 244, .mtu = TPP_HOST_UDP_MTU, .max_message = 64};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};
constinit bluetooth::Memory<> g_memory;  // declared before the storage: it ends after it
constinit Storage<kLimits> g_storage;
constinit Storage<kUdpLimits> g_udp;

}  // namespace

/// Opens a Bluetooth link (UDP is not supported on this board) and pumps it while it is
/// open.
int main() {
  auto udp = udp::Connect(g_udp, "192.0.2.9:4001", kConfig);
  printk("udp::Connect: %d (Unsupported expected)\n",
         static_cast<int>(udp.status().value()));
  auto made = bluetooth::Connect(g_storage, g_memory, "link-nrf52840", kConfig);
  if (!made) {
    printk("bluetooth::Connect failed: %d\n", static_cast<int>(made.status().value()));
    return 0;
  }
  const Connection& c = made.value();
  while (c.open()) {
    const std::uint64_t next = c.pump(tpp_os_now_ms());
    c.wait(next);
  }
  return 0;
}
