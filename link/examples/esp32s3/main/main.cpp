// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/esp32s3/main/main.cpp The thermometer device on an ESP32-S3: the
 * application of examples/thermometer/device.hpp, the same source that the host program
 * runs, over the transport that Kconfig picked (menu "Thermometer example"): Bluetooth by
 * default, advertising a name, UDP over Wi-Fi, MQTT over Wi-Fi, or serial over the chip's
 * USB socket. The line that calls the factory is the only one that names a transport. On
 * a board (ESP32-S3 rev v0.2, 2026-12-28) Bluetooth (with a Pixel 9 Pro on Android 17),
 * USB serial and UDP over Wi-Fi have run (README.md); MQTT has been seen to start its
 * connections there but no call over it is recorded. The memory is static and
 * constant-initialised. @ingroup link_examples */
#include <cstdint>
#include <cstdio>

#include "link/examples/thermometer/device.hpp"
#include "sdkconfig.h"
#include "storage.h"
#if CONFIG_LINK_EXAMPLE_TRANSPORT_UDP
#include "link/drivers/udp/udp.hpp"
#include <cstring>

#include "wifi.h"
#elif CONFIG_LINK_EXAMPLE_TRANSPORT_MQTT
#include <cstring>

#include "esp_timer.h"
#include "link/drivers/mqtt/mqtt.hpp"
#include "link/platforms/stacks/mqtt/client/client.h"
#include "wifi.h"
#elif CONFIG_LINK_EXAMPLE_TRANSPORT_USB
#include "board.h"
#include "link/drivers/serial/serial.hpp"
#else
#include "link/drivers/bluetooth/bluetooth.hpp"
#endif

static_assert(__cplusplus >= 202002L, "the C++ layer of Link is C++20");

namespace {

#if CONFIG_LINK_EXAMPLE_TRANSPORT_BLUETOOTH
constinit tpp::link::bluetooth::Memory<>
    g_bluetooth;  // the binding's bytes: before the Storage, which ends first
#endif
#if CONFIG_LINK_EXAMPLE_TRANSPORT_MQTT
constinit tpp_mqtt_client g_client =
    {};  // the client of the broker, its buffer, its calls, and the device end
constinit std::uint8_t g_client_buffer[TPP_MQTT_CLIENT_BUFFER(thermometer::kLimits.mtu)] =
    {};
constinit tpp_mqtt_ops g_client_ops = {};
constinit tpp::link::mqtt::Device<thermometer::kLimits.mtu> g_mqtt;
constinit char g_broker[32] =
    {};  // "a.b.c.d:port", which the driver keeps the address of

// Every 2 s, from the timer task: a line when a connection to the broker began or ended
// (the counters are single words, written by the link's task).
void Report(void*) {
  static std::uint32_t seen = 0;
  const tpp_link_mqtt_stats& s = g_mqtt.net.stats;
  if (s.connects + s.downs == seen) {
    return;
  }
  seen = s.connects + s.downs;
  std::printf(
      "mqtt: broker %s: %u connected, %u ended (connack %u, suback %u, lost %u)\n",
      g_broker, static_cast<unsigned>(s.connects), static_cast<unsigned>(s.downs),
      static_cast<unsigned>(s.last_connack), static_cast<unsigned>(s.last_suback),
      static_cast<unsigned>(s.last_lost));
}
#endif
#if CONFIG_LINK_EXAMPLE_TRANSPORT_USB
constinit tpp::link::Storage<thermometer::kLineLimits> g_storage;
#else
constinit tpp::link::Storage<thermometer::kLimits> g_storage;
#endif

}  // namespace

/// The entry point of ESP-IDF: opens the link over the transport of the build and runs
/// the thermometer device on it.
extern "C" void app_main(void) {
  if (!example_storage_start()) {
    return;  // NVS first, for every configuration: the radio keeps its calibration there
  }
#if CONFIG_LINK_EXAMPLE_TRANSPORT_UDP
#if CONFIG_LINK_EXAMPLE_WIFI_OWN
  char peer[32] = {};
  if (!example_wifi_own(CONFIG_LINK_EXAMPLE_WIFI_SSID, CONFIG_LINK_EXAMPLE_WIFI_PASSWORD,
                        peer, 16)) {
    return;
  }
  std::strcat(peer, ":4001");  // the port that the app binds
#define EXAMPLE_PEER peer
#else
  if (!example_wifi_start(CONFIG_LINK_EXAMPLE_WIFI_SSID,
                          CONFIG_LINK_EXAMPLE_WIFI_PASSWORD, 30000)) {
    return;
  }
#define EXAMPLE_PEER CONFIG_LINK_EXAMPLE_PEER
#endif
  auto made = tpp::link::udp::Connect(
      g_storage, EXAMPLE_PEER, thermometer::kConfig,
      tpp::link::udp::Options{.bind_port =
                                  static_cast<std::uint16_t>(CONFIG_LINK_EXAMPLE_PORT)});
#elif CONFIG_LINK_EXAMPLE_TRANSPORT_MQTT
#if CONFIG_LINK_EXAMPLE_WIFI_OWN
  if (!example_wifi_own(CONFIG_LINK_EXAMPLE_WIFI_SSID, CONFIG_LINK_EXAMPLE_WIFI_PASSWORD,
                        g_broker, 16)) {
    return;
  }
  std::strcat(g_broker, ":1883");
#else
  if (!example_wifi_start(CONFIG_LINK_EXAMPLE_WIFI_SSID,
                          CONFIG_LINK_EXAMPLE_WIFI_PASSWORD, 30000)) {
    return;
  }
  std::snprintf(g_broker, sizeof g_broker, "%s", CONFIG_LINK_EXAMPLE_BROKER);
#endif
  if (tpp_mqtt_client_init(&g_client, g_client_buffer, sizeof g_client_buffer, nullptr,
                           &g_client_ops) != TPP_LINK_OK) {
    return;
  }
  auto made = tpp::link::mqtt::Connect(g_storage, g_mqtt, g_client_ops, "thermometer",
                                       thermometer::kConfig, {.broker = g_broker});
  static constexpr esp_timer_create_args_t kReport = {.callback = &Report,
                                                      .arg = nullptr,
                                                      .dispatch_method = ESP_TIMER_TASK,
                                                      .name = "mqtt",
                                                      .skip_unhandled_events = true};
  esp_timer_handle_t timer = nullptr;
  if (esp_timer_create(&kReport, &timer) == ESP_OK) {
    esp_timer_start_periodic(timer, 2000000);
  }
#elif CONFIG_LINK_EXAMPLE_TRANSPORT_USB
  tpp_board_entropy_enable();  // no radio here: the nonce needs another source
  auto made = tpp::link::serial::Connect(g_storage, "usb", thermometer::kConfig);
#else
  auto made = tpp::link::bluetooth::Connect(
      g_storage, g_bluetooth, CONFIG_LINK_EXAMPLE_NAME, thermometer::kConfig);
#endif
  if (!made) {
    std::printf("link: connect failed: %d\n", static_cast<int>(made.status().value()));
    return;
  }
  thermometer::Device device(made.value());
  if (!device.Start()) {
    return;
  }
  device.Run();  // pump, then wait until the time that pump gave back; for ever
}
