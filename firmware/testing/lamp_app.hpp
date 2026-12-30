// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/testing/lamp_app.hpp lamp_app.hpp: what a generator would write for the
 * test service of testing/fixture (lamp.proto), by hand: the wiring table, the sizes of
 * the link, the parts, and the binding of each method to the member function of the
 * application that has the same name. It is "tables and bindings only": the rest is
 * tpp::fw::AppBase and the runner. @ingroup fw_testing */
#ifndef TPP_FIRMWARE_TESTS_LAMP_APP_HPP_
#define TPP_FIRMWARE_TESTS_LAMP_APP_HPP_

#include <cstring>

#include "fwtest/v1/lamp.service.hpp"  // Link's output, role=both (testing/fixture)
#include "tpp/firmware.hpp"

namespace fwtest::v1 {

/// The pin of the part "led" (the simulated chip's: the pin of a real board is not
/// known).
inline constexpr std::uint32_t kLedPin = 2;
inline constexpr std::uint32_t kRelayPin = 3;   ///< The pin of the part "relay".
inline constexpr std::uint32_t kButtonPin = 4;  ///< The pin of the part "button".

/// From firmware.yaml: which part is on which pin. The led is off when safe and does not
/// need the link; the relay is off when safe and needs it.
inline constexpr tpp::fw::Wire kWiring[] = {
    {"led", kLedPin, tpp::fw::Role::Output, tpp::fw::Active::High, 0, false},
    {"relay", kRelayPin, tpp::fw::Role::Output, tpp::fw::Active::High, 0, true},
    {"button", kButtonPin, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false},
};

/// The sizes of the link of the device, from the numbers that Link generated; the largest
/// message is the table's.
inline constexpr tpp::link::Limits kLimits{.max_packet = 244,
                                           .mtu = 244,
                                           .channels = fwtest_table::kChannelsNeeded,
                                           .max_message = fwtest_table::kMaxMessage,
                                           .rx_slots = 1,
                                           .tx_slots = 1,
                                           .max_calls = 2,
                                           .handlers = fwtest_table::kHandlersNeeded,
                                           .stream_window = 0,
                                           .parked = 2};
static_assert(fwtest_table::Fits(kLimits) && link::Lamp::Fits(kLimits),
              "the limits must fit the table and the service");

/// The memory of the link of the device: no heap.
using Store = tpp::link::Storage<kLimits>;

/// What Link needs to know about this side: the names, the schema digest and the protobuf
/// codec of the payloads.
inline tpp::link::Config LinkConfig() {
  return tpp::link::Config{.names = fwtest_table::kNames,
                           .schema_digest = fwtest_table::kSchemaDigest,
                           .codecs = {tpp::link::Codec::Protobuf}};
}

/// The parts of the application, as firmware.yaml wires them.
struct Parts {
  tpp::fw::Led led{kWiring[0]};  ///< The LED.
  /// The relay (an output that needs the link).
  tpp::fw::Led relay{kWiring[1]};
  /// The button, to ground with a pull-up.
  tpp::fw::Button button{kWiring[2], tpp::fw::Button::Pull::Up};
};

/// The base of the owner's App: it has the parts and binds each method of the service to
/// the member function of App of the same name.
template <class App> class LampApp : public tpp::fw::AppBase<App> {
 public:
  Parts parts;  ///< The parts, for the owner's methods.

  /// Gives the runner the wiring table and the parts. It needs no link, so a board calls
  /// it, then runner.boot(), before it opens the link. Ok, or why not.
  tpp::link::Status wire(tpp::fw::Runner& runner) {
    tpp::link::Status st = runner.wire(kWiring);
    for (tpp::fw::Part* part : {static_cast<tpp::fw::Part*>(&parts.led),
                                static_cast<tpp::fw::Part*>(&parts.relay),
                                static_cast<tpp::fw::Part*>(&parts.button)}) {
      if (st) {
        st = runner.add(*part);
      }
    }
    return st;
  }

  /// Joins the app to the link of conn and to the runner: the service and each method the
  /// App has. Ok, or why not.
  tpp::link::Status bind(tpp::link::Connection conn, tpp::fw::Runner& runner) {
    tpp::link::Status st;
    const link::Lamp service = link::Lamp::Use(conn, link::Lamp::Codecs{});
    if (st && !service.status()) {
      st = service.status();
    }
    App* app = static_cast<App*>(this);
    // A method the App does not have is not served: Link answers it NoHandler, which the
    // caller sees as Unimplemented.
    if constexpr (requires(App& a, const SwitchRequest& q, State& s) {
                    a.Switch(q, s);
                  }) {
      if (st) {
        st = service.Switch().Serve(
            [app](const SwitchRequest& q,
                  tpp::link::Reply<State> reply) -> tpp::link::Status {
              State out;
              return app->answer(reply, out, [&](State& s) { return app->Switch(q, s); });
            });
      }
    }
    if constexpr (requires(App& a, const GetRequest& q, State& s) { a.Get(q, s); }) {
      if (st) {
        st = service.Get().Serve(
            [app](const GetRequest& q,
                  tpp::link::Reply<State> reply) -> tpp::link::Status {
              State out;
              return app->answer(reply, out, [&](State& s) { return app->Get(q, s); });
            });
      }
    }
    if constexpr (requires(App& a, const DimRequest& q, State& s) { a.Dim(q, s); }) {
      if (st) {
        st = service.Dim().Serve(
            [app](const DimRequest& q,
                  tpp::link::Reply<State> reply) -> tpp::link::Status {
              State out;
              return app->answer(reply, out, [&](State& s) { return app->Dim(q, s); });
            });
      }
    }
    if constexpr (requires(App& a, const EchoRequest& q, EchoRequest& s) {
                    a.Echo(q, s);
                  }) {
      if (st) {
        st = service.Echo().Serve(
            [app](const EchoRequest& q,
                  tpp::link::Reply<EchoRequest> reply) -> tpp::link::Status {
              EchoRequest out;
              return app->answer(reply, out,
                                 [&](EchoRequest& s) { return app->Echo(q, s); });
            });
      }
    }
    return st ? this->bind_runner(conn, runner) : st;
  }
};

}  // namespace fwtest::v1

#endif  // TPP_FIRMWARE_TESTS_LAMP_APP_HPP_
