// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/main_posix.cpp The starter device on a computer, in
 * C++: the device of device.hpp over UDP on 127.0.0.1, the temperature of the ramp and
 * the clock of the OS port. Usage: starter_device_cpp LOCAL_PORT REMOTE_PORT [SECONDS] It
 * runs until SIGINT or SIGTERM, or for SECONDS when given, and says what it does in lines
 * that begin with "device: ", the lines of ../main_posix.c. Exit code: 0 it ran and
 * stopped; 2 usage; 4 the port is taken; 1 anything else. @ingroup link_examples */
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>

#include "device.hpp"
#include "link/drivers/udp/udp.hpp"
#include "link/platforms/os/os.h"
#include "ramp.hpp"
#include "report.hpp"

namespace {

constexpr unsigned long kMaxPort = 65535;  ///< The largest port.
constexpr int kExitUsage = 2;              ///< Exit code: usage.
constexpr int kExitPort = 4;               ///< Exit code: the port is taken.

/// The memory of the link: yours, and constant-initialised.
constinit tpp::link::Storage<starter::kLimits> g_storage;
tpp::link::Connection g_conn;  ///< The link, once it is open.
/// The device, made when the link is.
std::optional<starter::Device> g_device;
starter::Ramp g_ramp;  ///< The temperature source.
/// Set by the signal handlers.
volatile std::sig_atomic_t g_stop = 0;

/// SIGINT and SIGTERM: leave the loop.
extern "C" void OnSignal(int) {
  g_stop = 1;
}

/// A port or a number of seconds from a word of the command line: 1 to 65535.
bool PortOf(const char* word, std::uint32_t& port) {
  char* end = nullptr;
  const unsigned long v = std::strtoul(word, &end, 10);
  if (end == word || *end != '\0' || v < 1ul || v > kMaxPort) {
    return false;
  }
  port = static_cast<std::uint32_t>(v);
  return true;
}

/// Connects over UDP and starts the device; the exit code.
int OpenLink(std::uint32_t local, std::uint32_t remote) {
  char address[32];
  std::snprintf(address, sizeof address, "127.0.0.1:%u", static_cast<unsigned>(remote));
  const auto made = tpp::link::udp::Connect(
      g_storage, address, starter::kConfig,
      tpp::link::udp::Options{.bind_address = "127.0.0.1",
                              .bind_port = static_cast<std::uint16_t>(local),
                              .mtu = starter::kUnit});
  if (made.status() == tpp::link::Status::Io) {
    return kExitPort;
  }
  if (!made || !starter::WatchEvents(made.value())) {
    return 1;
  }
  g_conn = made.value();
  g_device.emplace(made.value(),
                   starter::Device::Hooks{.user = &g_ramp,
                                          .temperature = starter::Ramp::Read,
                                          .note = starter::ReportNote});
  return g_device->Start(tpp_os_now_ms()) ? 0 : 1;
}

}  // namespace

/// Runs the C++ starter device over UDP between two local ports, for SECONDS or until a
/// signal.
int main(int argc, char* const* argv) {
  std::uint32_t local = 0, remote = 0, seconds = 0;
  (void)std::setvbuf(stdout, nullptr, _IOLBF, 0);
  if (argc < 3 || argc > 4 || !PortOf(argv[1], local) || !PortOf(argv[2], remote) ||
      (argc == 4 && !PortOf(argv[3], seconds))) {
    std::fprintf(stderr, "usage: %s LOCAL_PORT REMOTE_PORT [SECONDS]\n", argv[0]);
    return kExitUsage;
  }
  std::printf(
      "device: starter_device_cpp (C++, runtime-cpp), UDP 127.0.0.1:%u to 127.0.0.1:%u\n",
      static_cast<unsigned>(local), static_cast<unsigned>(remote));
  std::printf("device: table: %zu names, names digest 0x%08x, schema digest 0x%08x\n",
              link_table::kTableSize, static_cast<unsigned>(link_table::kNamesDigest),
              static_cast<unsigned>(link_table::kSchemaDigest));
  (void)std::signal(SIGINT, OnSignal);
  (void)std::signal(SIGTERM, OnSignal);
  if (const int rc = OpenLink(local, remote); rc != 0) {
    std::printf("device: %s\n",
                rc == kExitPort ? "cannot bind the port" : "set-up failed");
    return rc;
  }
  std::printf("device: listening\n");
  const std::uint64_t start = tpp_os_now_ms();
  while (g_stop == 0 &&
         (seconds == 0 ||
          tpp_os_now_ms() - start < static_cast<std::uint64_t>(seconds) * 1000u)) {
    (void)g_conn.wait(
        g_device.value().Step(tpp_os_now_ms()));  // the time that Step gave back; a
                                                  // datagram wakes the wait earlier
  }
  g_conn.close();
  std::printf("device: stopped\n");
  return 0;
}
