// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/esp32s3/main/main.cpp The starter device in C++ on an
 * ESP32-S3: the device of ../../device.hpp over UDP on Wi-Fi or over Bluetooth (NimBLE),
 * by Kconfig ("Starter device (C++)"). The program is the same for both: only the line
 * that calls the factory differs. The temperature is the ramp of ramp.hpp, because the
 * board code of this repository has no hook for the chip's own temperature sensor; the
 * lines "device: ..." go to the console. It compiles and links for the ESP32-S3 and has
 * never run on a device. The memory is static. @ingroup link_examples */
#include <cstdint>
#include <cstdio>
#include <optional>

#include "device.hpp"
#include "link/platforms/os/os.h"
#include "ramp.hpp"
#include "report.hpp"
#include "sdkconfig.h"
#if CONFIG_STARTER_TRANSPORT_UDP
#include "link/drivers/udp/udp.hpp"
#include "wifi.h"
#else
#include "link/drivers/bluetooth/bluetooth.hpp"
#endif

static_assert(__cplusplus >= 202002L, "the C++ layer of Link is C++20");

namespace {

constexpr std::uint32_t kWifiTimeoutMs = 30000;  ///< How long to wait for an address.

#if CONFIG_STARTER_TRANSPORT_BLUETOOTH
/// The binding's bytes: before the Storage, which ends first.
constinit tpp::link::bluetooth::Memory<starter::kUnit> g_bluetooth;
#endif
/// The memory of the link: static, constant-initialised.
constinit tpp::link::Storage<starter::kLimits> g_storage;
/// The device, made when the link is.
std::optional<starter::Device> g_device;
starter::Ramp g_ramp;  ///< The temperature source.

/// The transport of the build: the link in g_storage; the result of the factory. This is
/// the only function that names a transport.
tpp::link::Result<tpp::link::Connection> ConnectLink() {
#if CONFIG_STARTER_TRANSPORT_UDP
  if (!starter_wifi_start(CONFIG_STARTER_WIFI_SSID, CONFIG_STARTER_WIFI_PASSWORD,
                          kWifiTimeoutMs)) {
    return tpp::link::Status::Io;
  }
  return tpp::link::udp::Connect(
      g_storage, CONFIG_STARTER_PEER, starter::kConfig,
      tpp::link::udp::Options{
          .bind_port = static_cast<std::uint16_t>(CONFIG_STARTER_PORT),
          .mtu = starter::kUnit});
#else
  return tpp::link::bluetooth::Connect(g_storage, g_bluetooth, CONFIG_STARTER_NAME,
                                       starter::kConfig);
#endif
}

}  // namespace

/// The entry point of ESP-IDF: opens the link and runs the starter device on it for ever.
extern "C" void app_main(void) {
  const auto made = ConnectLink();
  if (!made || !starter::WatchEvents(made.value())) {
    std::printf("device: set-up failed: %d\n", static_cast<int>(made.status().value()));
    return;
  }
  const tpp::link::Connection conn = made.value();
  g_device.emplace(conn, starter::Device::Hooks{.user = &g_ramp,
                                                .temperature = starter::Ramp::Read,
                                                .note = starter::ReportNote});
  if (const tpp::link::Status st = g_device->Start(tpp_os_now_ms()); !st) {
    std::printf("device: set-up failed: %d\n", static_cast<int>(st.value()));
    return;
  }
  std::printf("device: listening\n");
  for (;;) {
    (void)conn.wait(
        g_device->Step(tpp_os_now_ms()));  // the time that Step gave back; a datagram or
                                           // a Bluetooth event wakes the wait earlier
  }
}
