// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/testing/rig.hpp rig.hpp: the device (the owner's app on a runner, over
 * the simulated chip) and the host on one wire in memory, and a clock that a test moves.
 * @ingroup fw_testing */
#ifndef TPP_FIRMWARE_TESTS_RIG_HPP_
#define TPP_FIRMWARE_TESTS_RIG_HPP_

#include "gtest/gtest.h"
#include "host.hpp"
#include "lamp_app.hpp"
#include "link/drivers/memory/memory.hpp"
#include "tpp/hw_sim.hpp"

namespace tpp_fw_test {

/// The owner's application of most tests: the LED and the relay follow Switch, Get says
/// the LED, Echo gives the bytes back. It has no Dim.
//! [app]
struct LampDevice : fwtest::v1::LampApp<LampDevice> {
  int started_runs = 0;  ///< How many times started() ran.
  int up_runs = 0;       ///< How many times link_up() ran.
  int lost_runs = 0;     ///< How many times link_lost() ran.
  int echo_runs = 0;     ///< How many times Echo ran.
  /// Runs on leaving Check.
  void started() {
    ++started_runs;
  }
  /// Runs when the session opens.
  void link_up() {
    ++up_runs;
  }
  /// Runs when the session is lost.
  void link_lost() {
    ++lost_runs;
  }
  /// Switches the LED and the relay, and says the LED.
  tpp::link::Rpc Switch(const fwtest::v1::SwitchRequest& q, fwtest::v1::State& s) {
    parts.led.set(q.on);
    parts.relay.set(q.on);
    s.on = parts.led.is_on();
    return tpp::link::Rpc::Ok;
  }
  //! [app]
  /// Says whether the LED is on.
  tpp::link::Rpc Get(const fwtest::v1::GetRequest&, fwtest::v1::State& s) {
    s.on = parts.led.is_on();
    return tpp::link::Rpc::Ok;
  }
  /// Gives the bytes back.
  tpp::link::Rpc Echo(const fwtest::v1::EchoRequest& q, fwtest::v1::EchoRequest& s) {
    ++echo_runs;
    s = q;
    return tpp::link::Rpc::Ok;
  }
};

/// The device and the host on one wire. AppT is LampDevice or another application on
/// LampApp.
template <class AppT = LampDevice> struct Rig {
  tpp::link::memory::Wire<244> wire;  ///< The wire.
  fwtest::v1::Store store;            ///< The memory of the device's link.
  tpp::fw::Runner runner;             ///< The runner of the device.
  AppT app;                           ///< The owner's application.
  tpp::link::Connection device;       ///< The device's link.
  Host host;                          ///< The host.
  std::uint64_t now = 1000;           ///< The clock in milliseconds.
  tpp::link::Status started;          ///< The result of the runner's start.

  /// A rig whose runner has these times. The simulated chip is not reset: the test says
  /// what state it is in (tpp::fw::sim::reset or power_loss).
  explicit Rig(const tpp::fw::RunnerOptions& options = tpp::fw::RunnerOptions{})
      : runner(options) {}
  /// The order of every entry: wire, boot, open the device's end, bind, start (Check,
  /// LinkWait); nothing is pumped yet. Also the host's end of the wire when with_host.
  /// False when any of it failed, except a refusal of the hw, which shows in started.
  bool Start(bool with_host = true) {
    if (!wire.status()) {
      return false;
    }
    if (!app.wire(runner)) {
      return false;
    }
    if (!runner.boot(now)) {
      return false;
    }
    auto made = tpp::link::memory::Connect(store, wire.a(), fwtest::v1::LinkConfig());
    if (!made) {
      return false;
    }
    device = made.value();
    if (!app.bind(device, runner)) {
      return false;
    }
    started = runner.start(now);
    return !with_host || host.Start(wire.b());
  }
  /// Wires, boots and starts with no link at all (it could not be opened): the outputs
  /// must stay at their safe levels.
  bool StartWithoutLink() {
    return app.wire(runner) && runner.boot(now) && runner.start(now).ok();
  }
  /// Runs the device's round and the host's pump one millisecond at a time until done()
  /// or ms have passed.
  template <class F> bool RunUntil(const F& done, std::uint32_t ms = 5000) {
    for (std::uint32_t i = 0; i < ms && !done(); ++i, ++now) {
      runner.run_due(now);
      host.pump(now);
    }
    return done();
  }
  /// Runs for ms milliseconds.
  void RunFor(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; ++i, ++now) {
      runner.run_due(now);
      host.pump(now);
    }
  }
  /// Runs until the session is open on both sides.
  bool RunOpen() {
    return RunUntil(
        [this] { return runner.life() == tpp::fw::Life::Running && host.opened; });
  }
  /// Runs until the last call of the host has ended.
  bool RunAnswer() {
    return RunUntil([this] { return host.answer.done; });
  }
  /// Closes both ends before the wire goes.
  ~Rig() {
    host.Close();
    device.close();
  }
};

}  // namespace tpp_fw_test

#endif  // TPP_FIRMWARE_TESTS_RIG_HPP_
