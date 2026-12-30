// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/examples/stall/stall_host.cc The thermometer app as an MQTT host for the measurement of link#22 (the Go harness of runtime-go, mqtt/stall_test.go, starts it as STALL_CHOST): it makes N calls of
 * SetInterval one after the other to the device "dev-001" over Link's own MQTT client, times each, and prints one line:
 *   ROW c++-host calls=N ok=1 p50=..ms p90=..ms p99=..ms max=..ms over100ms=K readings=R
 *   stall_host host BROKER:PORT N       (a further argument, as the harness gives for a trace, is ignored)
 * The device is the program of the harness (it publishes an acknowledged reading on a period and echoes the call). Exit status 0 when all N calls were answered. @ingroup link_examples */
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "link/drivers/mqtt/mqtt.hpp"
#include "link/examples/thermometer/device.hpp"
#include "link/platforms/os/os.h"
#include "link/platforms/stacks/mqtt/client/client.h"

namespace {

using namespace tpp::link;
using namespace thermometer;

constinit Storage<kLimits> g_storage;                                       ///< The link of the app.
constinit tpp_mqtt_client g_client = {};                                    ///< The client of the broker.
constinit std::uint8_t g_buffer[TPP_MQTT_CLIENT_BUFFER(kLimits.mtu)] = {};  ///< Its buffer.
constinit mqtt::Host<1, kLimits.mtu> g_host;                                ///< The host end, with one link.
tpp_mqtt_ops g_ops = {};                                                    ///< The table of the client.
constexpr const char* kDevice = "dev-001";                                  ///< The device of the harness.

/** The calls, one after the other, each timed. */
class Calls {
 public:
  /** An app over c that makes n calls. */
  Calls(Connection c, std::uint32_t n) : c_(c), want_(n) {}
  /** Counts the readings; Ok, or what the link answers. */
  Status Start() {
    return c_->on(kReading, [this](const Reading&) { ++readings_; });
  }
  /** One round: pumps, and starts the next call when the session is open and none is out. False when the link refused a call for good. */
  bool Step(std::uint64_t now) {
    next_ = c_.pump(now);
    if (c_->state() != State::Open || busy_ || done_ >= want_) {
      return true;
    }
    asked_ = std::chrono::steady_clock::now();
    auto started = c_->call(kSetInterval, Interval{250}, 8000, [this](const Outcome<Interval>& o) { Ended(o); }, now);
    if (!started) {
      return started.status() == Status::Busy;
    }
    busy_ = true;
    call_ = std::move(started.value());
    next_ = c_.pump(now);  // send it now: the time from before the call would let the wait sleep over it
    return true;
  }
  /** Sleeps until the time the pump gave back, or until. */
  void Wait(std::uint64_t until) {
    c_.wait(std::min(next_, until));
  }
  /** True when every call has ended. */
  bool Over() const {
    return done_ >= want_;
  }
  /** Prints the row; true when all calls were answered. */
  bool Report() {
    std::sort(ms_.begin(), ms_.end());
    const auto at = [this](double share) { return ms_.empty() ? 0.0 : ms_[static_cast<std::size_t>(share * static_cast<double>(ms_.size() - 1))]; };
    std::uint32_t over = 0;
    for (const double v : ms_) {
      over += v > 100.0 ? 1U : 0U;
    }
    std::printf("ROW c++-host calls=%u ok=%d p50=%.3fms p90=%.3fms p99=%.3fms max=%.3fms over100ms=%u readings=%u\n", done_, wrong_ == 0 ? 1 : 0, at(0.5),
                at(0.9), at(0.99), at(1.0), over, readings_);
    return done_ == want_ && wrong_ == 0;
  }

 private:
  /** A call ended: its time, and whether the device echoed the interval. */
  void Ended(const Outcome<Interval>& o) {
    ms_.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - asked_).count());
    if (!o.ok() || o.value.ms != 250) {
      ++wrong_;
    }
    ++done_;
    busy_ = false;
  }

  Connection c_;                                              ///< The link.
  Call call_;                                                 ///< The call that is out.
  std::chrono::steady_clock::time_point asked_;               ///< When it was asked.
  std::vector<double> ms_;                                    ///< The time of every call.
  std::uint64_t next_ = 0;                                    ///< When the pump wants to be called.
  std::uint32_t want_, done_ = 0, wrong_ = 0, readings_ = 0;  ///< Calls asked, ended, wrong; readings seen.
  bool busy_ = false;                                         ///< A call is out.
};

}  // namespace

/** The program: see the top of this file. */
int main(int argc, char* const* argv) {
  if (argc < 4 || std::strcmp(argv[1], "host") != 0) {
    std::puts("usage: stall_host host BROKER:PORT N");
    return 2;
  }
  if (tpp_mqtt_client_init(&g_client, g_buffer, sizeof g_buffer, nullptr, &g_ops) != TPP_LINK_OK) {
    return 1;
  }
  static const char* const devices[] = {kDevice};
  if (mqtt::Start(g_host, g_ops, {.broker = argv[2], .client_id = "stall-host"}, devices, 1) != Status::Ok) {
    return 1;
  }
  auto made = mqtt::Link(g_storage, g_host, kDevice, kConfig);
  if (!made) {
    return 1;
  }
  Calls calls(made.value(), static_cast<std::uint32_t>(std::strtoul(argv[3], nullptr, 10)));
  bool good = calls.Start() == Status::Ok;
  const std::uint64_t end = tpp_os_now_ms() + 20ULL * 60 * 1000;  // a stall must not hang the measurement
  for (std::uint64_t now = tpp_os_now_ms(); good && now < end && !calls.Over(); now = tpp_os_now_ms()) {
    good = calls.Step(now);
    if (good) {
      calls.Wait(end);
    }
  }
  made.value().close();  // while the calls that the link reports to are alive
  return good && calls.Report() ? 0 : 1;
}
