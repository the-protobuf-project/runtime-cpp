// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/pins/src/pin_desk_analog.cpp pin_desk_analog.cpp: the analog and PWM
 * commands over tpp/hw_analog.h, each after the pin rules and the abilities of the
 * board's table. @ingroup fw_pins */
#include "pin_codes.hpp"
#include "tpp/firmware/pins/pin_memory.hpp"

namespace tpp::fw {
using namespace pins;

Ending PinDesk::setup_analog(std::int32_t pin) {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) {
    return may;
  }
  if (!rules_.has_adc(pin)) {
    return {code::kInvalidArgument, "the pin has no ADC"};
  }
  Row* row = place(pin);
  if (row == nullptr) {
    return kNoRoom;
  }
  if (const Ending e = change(*row, pin, TPP_HW_PIN_INPUT, 0); !e.ok()) {
    return e;  // no pull and no drive; the first read makes the pad analog
  }
  row->use = Use::Analog;
  RememberPin(static_cast<std::uint32_t>(pin), false, 0);
  return {};
}

Ending PinDesk::read_mv(std::int32_t pin, std::int32_t& mv) const {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) {
    return may;
  }
  const Row* row = find(pin);
  if (row == nullptr) {
    return kNotSetUp;
  }
  if (row->use != Use::Analog) {
    return {code::kFailedPrecondition, "not an analog input"};
  }
  std::uint32_t got = 0;
  const Ending e = OfHw(tpp_hw_adc_read_mv(static_cast<std::uint32_t>(pin), &got));
  if (e.ok()) {
    mv = got > 65535u ? 65535 : static_cast<std::int32_t>(got);
  }
  return e;
}

Ending PinDesk::setup_pwm(std::int32_t pin, std::int32_t hz, std::uint8_t safe_level) {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) {
    return may;
  }
  if (!rules_.has_pwm(pin)) {
    return {code::kInvalidArgument, "the pin has no PWM"};
  }
  if (hz < static_cast<std::int32_t>(TPP_HW_PWM_MIN_HZ) ||
      hz > static_cast<std::int32_t>(TPP_HW_PWM_MAX_HZ)) {
    return {code::kOutOfRange, "pwm_hz is 10 to 40000"};
  }
  Row* row = place(pin);
  if (row == nullptr) {
    return kNoRoom;
  }
  const auto p = static_cast<std::uint32_t>(pin);
  const auto freq = static_cast<std::uint32_t>(hz);
  const std::uint32_t home = safe_level != 0 ? TPP_HW_PWM_FULL : 0u;
  const bool had = row->drives() && row->use == Use::Pwm;
  if (!had) {  // the channel first: with none free nothing has changed yet, and the pin
               // keeps what it did
    const std::int32_t rc = tpp_hw_pwm_setup(p, freq, home);
    if (rc != TPP_LINK_OK) {
      return rc == TPP_LINK_E_BUSY
                 ? Ending{code::kResourceExhausted, "no PWM channel is free"}
                 : OfHw(rc);
    }
  }
  if (row->watched) {
    (void)tpp_hw_pin_watch(p, TPP_HW_EDGE_NONE, 0, nullptr, nullptr);
  }
  *row = Row{};
  RememberPin(p, true, safe_level);  // before a write can drive it away from its safe
                                     // level: a crash must not leave it there
  row->pin = static_cast<std::int8_t>(pin);
  row->use = Use::Pwm;
  row->safe = safe_level;
  row->level = row->home();
  if (const Ending e = OfHw(tpp_hw_pin_setup(p, TPP_HW_PIN_OUTPUT, safe_level));
      !e.ok()) {  // the pad shows the safe level while the frequency changes
    safe(*row);   // the PWM still has the pad: the pin stays a PWM output, at its safe
                  // level
    return e;
  }
  const Ending e = OfHw(tpp_hw_pwm_setup(p, freq, home));
  if (!e.ok()) {  // the pad is a steady output at its safe level: give the channel back,
                  // the pin is not set up
    (void)tpp_hw_pwm_stop(p);
    *row = Row{};
  }
  return e;
}

Ending PinDesk::write_pwm(std::int32_t pin, std::int32_t permille) {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) {
    return may;
  }
  Row* row = find(pin);
  if (row == nullptr) {
    return kNotSetUp;
  }
  if (row->use != Use::Pwm) {
    return {code::kFailedPrecondition, "not a PWM output"};
  }
  if (permille < 0 || permille > static_cast<std::int32_t>(TPP_HW_PWM_FULL)) {
    return {code::kOutOfRange, "ratio is 0 to 1000"};
  }
  const Ending e = OfHw(tpp_hw_pwm_write(static_cast<std::uint32_t>(pin),
                                         static_cast<std::uint32_t>(permille)));
  if (e.ok()) {
    row->level = static_cast<std::uint16_t>(permille);
  }
  return e;
}

}  // namespace tpp::fw
