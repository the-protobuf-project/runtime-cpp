// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/testing/more_app.hpp more_app.hpp: an application with the three newer
 * parts, written by hand as the generated base is: a dimmer that needs the link, a button
 * and an analog sensor. It serves Dim of the test service (percent -> value of the
 * dimmer) and calls button_pressed() and button_released() of the owner's class, as the
 * generator's code does. @ingroup fw_testing */
#ifndef TPP_FIRMWARE_TESTS_MORE_APP_HPP_
#define TPP_FIRMWARE_TESTS_MORE_APP_HPP_

#include "lamp_app.hpp"
#include "tpp/hw_sim_analog.hpp"

namespace tpp_fw_test {

inline constexpr std::uint32_t kDimPin = 10;    ///< The pin of the dimmer.
inline constexpr std::uint32_t kPressPin = 11;  ///< The pin of the button.
inline constexpr std::uint32_t kSensorPin = 5;  ///< The pin of the analog sensor.

/// The wiring of this application: the dimmer is off when safe and needs the link; the
/// button is to ground with a pull-up; the sensor is on an ADC pin.
inline constexpr tpp::fw::Wire kMoreWiring[] = {
    {"dimmer", kDimPin, tpp::fw::Role::Output, tpp::fw::Active::High, 0, true},
    {"button", kPressPin, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false},
    {"sensor", kSensorPin, tpp::fw::Role::Sensor, tpp::fw::Active::High, 0, false},
};

/// The parts, as the generator constructs them: the dimmer at 20 kHz (a motor enable),
/// the button with its pull and 20 ms of debounce.
struct MoreParts {
  /// The dimmed output.
  tpp::fw::Dimmer dimmer{kMoreWiring[0], 20000};
  tpp::fw::Button button{kMoreWiring[1], tpp::fw::Button::Pull::Up, 20};  ///< The button.
  tpp::fw::AnalogSensor sensor{kMoreWiring[2]};                           ///< The sensor.
};

/// The base of the owner's class: the parts, wire() and bind() of the generated shape.
template <class App> class MoreApp : public tpp::fw::AppBase<App> {
 public:
  MoreParts parts;  ///< The parts.

  /// Gives the runner the wiring and the parts.
  tpp::link::Status wire(tpp::fw::Runner& runner) {
    tpp::link::Status st = runner.wire(kMoreWiring);
    for (tpp::fw::Part* part : {static_cast<tpp::fw::Part*>(&parts.dimmer),
                                static_cast<tpp::fw::Part*>(&parts.button),
                                static_cast<tpp::fw::Part*>(&parts.sensor)}) {
      if (st) {
        st = runner.add(*part);
      }
    }
    return st;
  }

  /// Serves Dim, watches the button and joins the runner.
  tpp::link::Status bind(tpp::link::Connection conn, tpp::fw::Runner& runner) {
    const fwtest::v1::link::Lamp service =
        fwtest::v1::link::Lamp::Use(conn, fwtest::v1::link::Lamp::Codecs{});
    tpp::link::Status st = service.status();
    App* app = static_cast<App*>(this);
    if (st) {
      st = service.Dim().Serve(
          [app](const fwtest::v1::DimRequest& q,
                tpp::link::Reply<fwtest::v1::State> reply) -> tpp::link::Status {
            fwtest::v1::State out;
            return app->answer(reply, out,
                               [&](fwtest::v1::State& s) { return app->Dim(q, s); });
          });
    }
    if (st) {
      st = runner.watch(parts.button, tpp::fw::Hook<bool>([app](bool down) {
                          (void)app;
                          if constexpr (requires(App& a) { a.button_pressed(); }) {
                            if (down) {
                              app->button_pressed();
                            }
                          }
                          if constexpr (requires(App& a) { a.button_released(); }) {
                            if (!down) {
                              app->button_released();
                            }
                          }
                        }));
    }
    return st ? this->bind_runner(conn, runner) : st;
  }
};

/// The owner's class.
struct MoreDevice : MoreApp<MoreDevice> {
  int pressed = 0;   ///< How often the button was pressed.
  int released = 0;  ///< How often it was released.
  /// The button went down.
  void button_pressed() {
    ++pressed;
  }
  /// The button came up.
  void button_released() {
    ++released;
  }
  /// Dims to percent; says whether the dimmer is above zero.
  tpp::link::Rpc Dim(const fwtest::v1::DimRequest& q, fwtest::v1::State& s) {
    if (parts.dimmer.set(q.percent * 10) != 0) {
      return tpp::link::Rpc::InvalidArgument;
    }
    s.on = parts.dimmer.value() > 0;
    return tpp::link::Rpc::Ok;
  }
};

}  // namespace tpp_fw_test

#endif  // TPP_FIRMWARE_TESTS_MORE_APP_HPP_
