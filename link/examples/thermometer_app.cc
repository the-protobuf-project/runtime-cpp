// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/thermometer_app.cc The app of the thermometer for a board: a
 * program of the computer that opens a serial port or a UDP socket, reads the
 * temperatures, and checks what the device answers: interval 250 is taken, interval 0 is
 * refused, then 200 calls one after the other are timed. It prints one line for each
 * check. thermometer_app serial /dev/cu.usbmodem2101 [SECONDS] thermometer_app udp
 * DEVICE_ADDRESS:4000 [SECONDS]        (binds port 4001, the default peer of the board's
 * program) thermometer_app mqtt BROKER_ADDRESS:1883 [SECONDS]       (the device
 * "thermometer" of the board's program, through the broker) thermometer_app mqtt-device
 * BROKER_ADDRESS:1883 [SECONDS]  (that device on this computer, to try the line above
 * without a board) Exit status 0: the session opened, every check passed and no reading
 * was missing. @ingroup link_examples */
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

#include "link/drivers/mqtt/mqtt.hpp"
#include "link/drivers/serial/serial.hpp"
#include "link/drivers/udp/udp.hpp"
#include "link/examples/thermometer/device.hpp"
#include "link/platforms/os/os.h"
#include "link/platforms/stacks/mqtt/client/client.h"

namespace {

using namespace tpp::link;
using namespace thermometer;

constinit Storage<kLineLimits> g_app;  // every transport

// MQTT: the client of the broker, and the two ends that a program can be.
constexpr const char* kDeviceId = "thermometer";
constinit tpp_mqtt_client g_client = {};
constinit std::uint8_t g_client_buffer[TPP_MQTT_CLIENT_BUFFER(kLimits.mtu)] = {};
constinit mqtt::Host<1, kLimits.mtu> g_host;
constinit mqtt::Device<kLimits.mtu> g_mqtt_device;

// The app's end over MQTT: a host with one link. The connection to the broker is made by
// the pump, so Connect does not say that the broker is away.
Result<Connection> OverMqtt(const char* broker, bool device) {
  static tpp_mqtt_ops ops = {};
  if (tpp_mqtt_client_init(&g_client, g_client_buffer, sizeof g_client_buffer, nullptr,
                           &ops) != TPP_LINK_OK) {
    return Status::BadState;
  }
  if (device) {
    return mqtt::Connect(g_app, g_mqtt_device, ops, kDeviceId, kConfig,
                         {.broker = broker});
  }
  static const char* const devices[] = {kDeviceId};
  const Status started = mqtt::Start(
      g_host, ops, {.broker = broker, .client_id = "thermometer-app"}, devices, 1);
  return started == Status::Ok ? mqtt::Link(g_app, g_host, kDeviceId, kConfig)
                               : Result<Connection>(started);
}

// The transport that the first argument names.
Result<Connection> Open(const char* how, const char* where, int* os_error) {
  if (std::strcmp(how, "serial") == 0) {
    return serial::Connect(g_app, where, kConfig, serial::Options{.os_error = os_error});
  }
  if (std::strcmp(how, "udp") == 0) {
    return udp::Connect(g_app, where, kConfig, udp::Options{.bind_port = 4001});
  }
  if (std::strcmp(how, "mqtt") == 0) {
    return OverMqtt(where, false);
  }
  if (std::strcmp(how, "mqtt-device") == 0) {
    return OverMqtt(where, true);
  }
  return Status::Unsupported;
}

constexpr std::uint32_t kTimedCalls = 200;

// The app: the readings as they come, and the calls one after the other.
class App {
 public:
  App(Connection c, std::uint32_t timed) : c_(c), want_(timed) {}

  Status Start() {
    began_ = tpp_os_now_ms();
    return c_->on(kReading, [this](const Reading& r) {
      const std::int32_t step = r.centi_c - last_;
      if (readings_ != 0 && step != 1 && step != -99) {
        ++gaps_;  // the device counts 21.50 to 22.49 and starts again
      }
      last_ = r.centi_c;
      if (readings_++ == 0) {
        std::printf("reading 1: %.2f C\n", r.centi_c / 100.0);
      }
    });
  }

  // One round; false when the link refused a call.
  bool Step(std::uint64_t now) {
    next_ = c_.pump(now);
    const bool open = c_->state() == State::Open;
    if (open != open_) {
      open_ = open;
      if (open) {
        ++sessions_;
      }
      std::printf("%s after %llu ms\n", open ? "open" : "not open",
                  static_cast<unsigned long long>(now - began_));
    }
    if (!open || busy_ || calls_ >= want_ + 3) {
      return true;
    }
    const std::uint32_t want = calls_ == 0           ? 250U
                               : calls_ == 1         ? 0U
                               : calls_ == want_ + 2 ? 1000U
                                                     : 250U;
    asked_ = std::chrono::steady_clock::now();
    auto started = c_->call(
        kSetInterval, Interval{want}, 2000,
        [this, want](const Outcome<Interval>& o) { Ended(want, o); }, now);
    if (!started) {
      return started.status() == Status::Busy;
    }
    busy_ = true;
    call_ = std::move(started.value());
    next_ = c_.pump(now);  // send it now: the time from before the call would let the
                           // wait sleep over it
    return true;
  }

  void Wait(std::uint64_t until) {
    c_.wait(std::min(next_, until));
  }

  // The summary; true when all is as it should be.
  bool Report(std::uint64_t now) {
    std::sort(took_ms_.begin(), took_ms_.end());
    const auto at = [this](double share) {
      return took_ms_.empty() ? 0.0
                              : took_ms_[static_cast<std::size_t>(
                                    share * static_cast<double>(took_ms_.size() - 1))];
    };
    std::printf(
        "calls: %u answered, %u wrong; round trip in ms: half within %.2f, 90%% %.2f, "
        "99%% %.2f, all %.2f\n",
        calls_, wrong_, at(0.5), at(0.9), at(0.99), at(1.0));
    std::printf("readings: %u in %.1f s, %u gaps; sessions: %u\n", readings_,
                static_cast<double>(now - began_) / 1000.0, gaps_, sessions_);
    return calls_ == want_ + 3 && wrong_ == 0 && readings_ > 0 && gaps_ == 0 &&
           sessions_ == 1;
  }

 private:
  void Ended(std::uint32_t want, const Outcome<Interval>& o) {
    took_ms_.push_back(std::chrono::duration<double, std::milli>(
                           std::chrono::steady_clock::now() - asked_)
                           .count());
    const bool right =
        want == 0 ? o.status == Rpc::InvalidArgument : o.ok() && o.value.ms == want;
    if (!right) {
      ++wrong_;
    }
    if (calls_ < 2 || !right) {
      std::printf("interval %u: status %d, %s\n", want, static_cast<int>(o.status),
                  right ? "as expected" : "WRONG");
    }
    ++calls_;
    busy_ = false;
  }

  Connection c_;
  Call call_;
  std::chrono::steady_clock::time_point asked_;
  std::vector<double> took_ms_;  // of every call
  std::uint64_t began_ = 0, next_ = 0;
  std::uint32_t want_, readings_ = 0, gaps_ = 0, sessions_ = 0, calls_ = 0, wrong_ = 0;
  std::int32_t last_ = 0;
  bool open_ = false, busy_ = false;
};

}  // namespace

/// Runs the app (or a device, for mqtt-device) over the transport named on the command
/// line for some seconds.
int main(int argc, char* const* argv) {
  if (argc < 3) {
    std::puts(
        "usage: thermometer_app serial PATH | udp ADDRESS:PORT | mqtt BROKER:PORT | "
        "mqtt-device BROKER:PORT, then [SECONDS [CALLS]]");
    return 2;
  }
  const std::uint64_t seconds = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 20;
  int os_error = 0;
  auto made = Open(argv[1], argv[2], &os_error);
  if (!made) {
    std::printf("connect failed: %d (errno %d)\n",
                static_cast<int>(made.status().value()), os_error);
    return 1;
  }
  const std::uint64_t end = tpp_os_now_ms() + seconds * 1000;
  if (std::strcmp(argv[1], "mqtt-device") == 0) {
    Device device(made.value());
    if (!device.Start()) {
      return 1;
    }
    for (std::uint64_t now = tpp_os_now_ms(); now < end; now = tpp_os_now_ms()) {
      made.value().wait(std::min(device.Step(now), end));
    }
    return 0;
  }
  App app(made.value(),
          argc > 4 ? static_cast<std::uint32_t>(std::strtoul(argv[4], nullptr, 10))
                   : kTimedCalls);
  if (!app.Start()) {
    return 1;
  }
  for (std::uint64_t now = tpp_os_now_ms(); now < end; now = tpp_os_now_ms()) {
    if (!app.Step(now)) {
      return 1;
    }
    app.Wait(end);
  }
  return app.Report(tpp_os_now_ms()) ? 0 : 1;
}
