// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/transport/tests/transport_test_rig.hpp The rig of transport_test.cpp:
 * its constants, types and helpers, apart from its tests. @ingroup fw_transport */
#ifndef FIRMWARE_TRANSPORT_TESTS_TRANSPORT_TEST_RIG_HPP_
#define FIRMWARE_TRANSPORT_TESTS_TRANSPORT_TEST_RIG_HPP_

#include <optional>
#include "crash_rig.hpp"
#include "rig.hpp"
#include "tpp/firmware/app/app.h"
#include "tpp/hw_sim_store.hpp"

using tpp::fw::OnBluetooth;      ///< Short for tpp::fw::OnBluetooth.
using tpp::fw::Transport;        ///< Short for tpp::fw::Transport.
using tpp::fw::TransportChoice;  ///< Short for tpp::fw::TransportChoice.
using tpp::fw::UseBluetooth;     ///< Short for tpp::fw::UseBluetooth.
using tpp::link::Connection;     ///< Short for tpp::link::Connection.
using tpp::link::Result;         ///< Short for tpp::link::Result.
using tpp::link::Status;         ///< Short for tpp::link::Status.
using tpp_fw_test::Host;         ///< Short for tpp_fw_test::Host.
namespace sim = tpp::fw::sim;    ///< Short for tpp::fw::sim.

/// The owner's application: Switch on chooses Bluetooth, Switch off the wire, as an owner
/// would write it.
struct ChoosingApp : fwtest::v1::LampApp<ChoosingApp> {
  /// Chooses and says what runs now.
  tpp::link::Rpc Switch(const fwtest::v1::SwitchRequest& q, fwtest::v1::State& s) {
    s.on = OnBluetooth();
    return use_bluetooth(q.on).ok() ? tpp::link::Rpc::Ok : tpp::link::Rpc::Internal;
  }
};

/// One start of a device that has both, in the order of the generated entry.
struct Device {
  /// What stands for the USB socket and for the radio.
  tpp::link::memory::Wire<244> cable, air;
  fwtest::v1::Store store;              ///< The memory of the one link.
  tpp::fw::Runner runner;               ///< The runner.
  ChoosingApp app;                      ///< The application.
  TransportChoice choice;               ///< What is tested.
  Connection conn;                      ///< The link.
  Host host;                            ///< The computer or the phone.
  std::uint64_t now = 1000;             ///< The clock.
  int wire_opens = 0, radio_opens = 0;  ///< How often each was tried.

  /// A device whose ini file says first.
  explicit Device(Transport first) : choice(first) {}
  /// Starts it; false when nothing could be opened.
  bool Start(bool wire_works = true, bool radio_works = true) {
    if (!app.wire(runner) || !runner.boot(now)) {
      return false;
    }
    const auto wire = [&]() -> Result<Connection> {
      ++wire_opens;
      return wire_works
                 ? tpp::link::memory::Connect(store, cable.a(), fwtest::v1::LinkConfig())
                 : Result<Connection>(Status::Io);
    };
    const auto radio = [&]() -> Result<Connection> {
      ++radio_opens;
      return radio_works
                 ? tpp::link::memory::Connect(store, air.a(), fwtest::v1::LinkConfig())
                 : Result<Connection>(Status::Io);
    };
    auto made = choice.open(runner.life() == tpp::fw::Life::Safe, wire, radio);
    if (!made) {
      return false;
    }
    conn = made.value();
    return app.bind(conn, runner).ok() && runner.start(now).ok();
  }
  /// Pumps both sides until done() or five seconds.
  template <class F> bool Until(const F& done) {
    for (int i = 0; i < 5000 && !done(); ++i, ++now) {
      runner.run_due(now);
      host.pump(now);
    }
    return done();
  }
  /// The host at the other end of t opens a session.
  bool Reached(Transport t) {
    return host.Start(t == Transport::Bluetooth ? air.b() : cable.b()) &&
           Until([this] { return host.opened && runner.serving(); });
  }
  /// The host asks for a transport; the answer says whether Bluetooth runs now.
  bool Ask(bool bluetooth) {
    return host.switch_lamp(bluetooth, now).ok() &&
           Until([this] { return host.answer.done; }) &&
           host.answer.status == tpp::link::Rpc::Ok;
  }
  /// Both ends close before the wires go.
  ~Device() {
    host.Close();
    conn.close();
  }
};

/// What a device whose ini file says the wire finds in the store.
inline Transport Wanted() {
  return TransportChoice(Transport::Wire).wanted();
}

#endif  // FIRMWARE_TRANSPORT_TESTS_TRANSPORT_TEST_RIG_HPP_
