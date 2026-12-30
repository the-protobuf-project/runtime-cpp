// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/thermometer.cc A thermometer and an app, joined by Link on this
 * machine: the app sets the interval with a call, and the thermometer publishes a
 * reading. The device is the application of thermometer/device.hpp, the very source that
 * the ESP32-S3 program runs (platforms/boards/esp32s3 and examples/esp32s3). The
 * transport is picked by one line of main: UDP (the default) or a wire in memory. Both
 * sides get the same Connection from the factory of their driver, so nothing else
 * changes. Run it: bazelisk run //link/examples:thermometer, or add the argument memory.
 * The argument loop runs the loop of the device, Run, on a thread of its own over UDP, as
 * a board runs it; otherwise one loop on this thread drives both sides, which a wire in
 * memory needs. @ingroup link_examples */
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <thread>
#include <utility>

#include "link/drivers/memory/memory.hpp"
#include "link/drivers/udp/udp.hpp"
#include "link/examples/thermometer/device.hpp"

namespace {

using namespace tpp::link;
using namespace thermometer;

// The wire in memory. It must live longer than the memory of the links: a link says
// goodbye over its wire when its storage goes.
memory::Wire<TPP_HOST_UDP_MTU> g_wire;
// The memory of both links: yours, and constant-initialised.
constinit Storage<kLimits> g_device, g_app;

// A free port of this machine, so that the two UDP sockets can name each other.
std::uint16_t FreePort() {
  tpp_host_udp u;
  const std::uint16_t port =
      tpp_host_udp_open(&u, nullptr, 0, 0) == TPP_LINK_OK ? tpp_host_udp_port(&u) : 0;
  tpp_host_udp_close(&u);
  return port;
}

// What names a transport: the factory line of each side. Connect opens what it needs and
// owns it; Use would borrow what you hold.
struct OverUdp {
  OverUdp() : device_port(FreePort()), app_port(FreePort()) {
    std::snprintf(to_device, sizeof to_device, "127.0.0.1:%u",
                  static_cast<unsigned>(device_port));
    std::snprintf(to_app, sizeof to_app, "127.0.0.1:%u", static_cast<unsigned>(app_port));
  }
  Result<Connection> Device() {
    return udp::Connect(g_device, to_app, kConfig,
                        udp::Options{.bind_port = device_port});
  }
  Result<Connection> App() {
    return udp::Connect(g_app, to_device, kConfig, udp::Options{.bind_port = app_port});
  }
  std::uint16_t device_port, app_port;
  char to_device[32] = {}, to_app[32] = {};
};
/// Both sides over a wire in memory.
struct OverMemory {
  Result<Connection> Device() {
    return memory::Connect(g_device, g_wire.a(), kConfig);
  }
  Result<Connection> App() {
    return memory::Connect(g_app, g_wire.b(), kConfig);
  }
};

// The app: sets the interval once the session is open and prints what it reads. It pumps
// with the time it is given and never waits.
//! [app]
struct App {
  explicit App(const Connection& c) : link(c) {}
  Status Start() {
    return link->on(kReading, [this](const Reading& r) {
      std::printf("app:    %.2f C\n", r.centi_c / 100.0);
      read = true;
    });
  }
  bool Step(std::uint64_t now) {
    link.pump(now);
    if (sent || link->state() != State::Open) {
      return true;
    }
    auto started = link->call(
        kSetInterval, Interval{500}, 1000,
        [this](const Outcome<Interval>& o) { replied = o.ok(); }, now);
    sent = static_cast<bool>(started);
    if (sent) {
      call = std::move(started.value());
    }
    return sent;
  }
  Connection link;
  Call call;
  bool sent = false, replied = false, read = false;
};
//! [app]

/// Runs the thermometer and its app over one kind of line: the device publishes, the app
/// calls; loop keeps going until a signal, else one round of each.
template <class Line> int Run(bool loop) {
  Line line;
  auto made_device = line.Device();
  auto made_app = line.App();
  if (!made_device || !made_app) {
    return 1;
  }
  Device device(made_device.value());
  App app(made_app.value());
  if (!device.Start() || !app.Start()) {
    return 1;
  }

  std::atomic<bool> device_done = false;
  std::thread board;  // with loop: the device's own task, as on a board
  if (loop) {
    board = std::thread([&device, &device_done] {
      device.Run(1, 1);  // until the reading is acknowledged and the call answered: the
                         // ack may come first
      device_done = true;
    });
  }
  // One loop drives the app, and the device too unless it has a thread; on real hardware
  // each side pumps its own link.
  bool ok = true;
  for (const std::uint64_t end = tpp_os_now_ms() + 5000; ok && tpp_os_now_ms() < end;) {
    const std::uint64_t now = tpp_os_now_ms();
    if (!loop) {
      device.Step(now);
    }
    ok = app.Step(now);
    if (app.replied && app.read &&
        (loop ? device_done.load() : device.acknowledged() >= 1)) {
      break;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  const bool done = ok && app.replied && app.read &&
                    (loop ? device_done.load() : device.acknowledged() >= 1);
  if (board.joinable()) {
    if (!done) {  // the device's loop is still running and would meet the destructors of
                  // the storage: leave at once
      std::puts("failed: no answer in 5 s");
      std::fflush(stdout);
      std::_Exit(1);
    }
    board.join();
  }
  std::puts(done ? "done:   the call was answered and the reading acknowledged"
                 : "failed: no answer in 5 s");
  return done ? 0 : 1;
}

}  // namespace

/// Runs the device and the app over memory or UDP.
int main(int argc, char* const* argv) {
  const bool in_memory = argc > 1 && std::strcmp(argv[1], "memory") == 0;
  const bool loop = argc > 1 && std::strcmp(argv[1], "loop") == 0;
  return in_memory ? Run<OverMemory>(false)
                   : Run<OverUdp>(loop);  // the one line that picks the transport
}
