// The thermometer device on an ESP32-S3: the application of examples/thermometer/device.hpp, the same source that the host program runs, over the transport that
// Kconfig picked (menu "Thermometer example"): Bluetooth by default, advertising a name, or UDP over Wi-Fi. The line that calls the factory is the only
// one that names a transport. It compiles and links for the ESP32-S3 and ran on a board once (README.md). The memory is static and constant-initialised.
#include <cstdint>
#include <cstdio>

#include "link/examples/thermometer/device.hpp"
#include "sdkconfig.h"
#include "storage.h"
#if CONFIG_LINK_EXAMPLE_TRANSPORT_UDP
#include "link/drivers/udp/udp.hpp"
#include "wifi.h"
#else
#include "link/drivers/bluetooth/bluetooth.hpp"
#endif

static_assert(__cplusplus >= 202002L, "the C++ layer of Link is C++20");

namespace {

#if CONFIG_LINK_EXAMPLE_TRANSPORT_BLUETOOTH
constinit tpp::link::bluetooth::Memory<> g_bluetooth;  // the binding's bytes: before the Storage, which ends first
#endif
constinit tpp::link::Storage<thermometer::kLimits> g_storage;

}  // namespace

extern "C" void app_main(void) {
  if (!example_storage_start()) return;  // NVS first, for every configuration: the radio keeps its calibration there
#if CONFIG_LINK_EXAMPLE_TRANSPORT_UDP
  if (!example_wifi_start(CONFIG_LINK_EXAMPLE_WIFI_SSID, CONFIG_LINK_EXAMPLE_WIFI_PASSWORD, 30000)) return;
  auto made = tpp::link::udp::Connect(g_storage, CONFIG_LINK_EXAMPLE_PEER, thermometer::kConfig,
                                      tpp::link::udp::Options{.bind_port = static_cast<std::uint16_t>(CONFIG_LINK_EXAMPLE_PORT)});
#else
  auto made = tpp::link::bluetooth::Connect(g_storage, g_bluetooth, CONFIG_LINK_EXAMPLE_NAME, thermometer::kConfig);
#endif
  if (!made) {
    std::printf("link: connect failed: %d\n", static_cast<int>(made.status().value()));
    return;
  }
  thermometer::Device device(made.value());
  if (!device.Start()) return;
  device.Run();  // pump, then wait until the time that pump gave back; for ever
}
