// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/device/src/device_pins.cpp device_pins.cpp: the commands on pins, the
 * log level and restart. Each value from the wire is checked here: nanopb checks no
 * range. @ingroup fw_device */
#include "device_rules.hpp"

namespace tpp::fw {
namespace d = device;

Ending DeviceService::ready() const {
  return runner_->serving() ? Ending{} : Ending{code::kUnimplemented, "not in safe mode"};
}

Ending DeviceService::setup(const tpp_firmware_v1_PinSetupCommand& in) {
  if (const Ending e = ready(); !e.ok()) {
    return e;
  }
  const int safe = d::Number(in.safe_level);
  if (safe < tpp_firmware_v1_Level_LEVEL_UNSPECIFIED ||
      safe > tpp_firmware_v1_Level_LEVEL_HIGH) {
    return {code::kInvalidArgument, "no such level"};
  }
  const auto to = [&](tpp_hw_pin_mode mode) {
    return desk_.setup(in.pin, mode, safe == tpp_firmware_v1_Level_LEVEL_HIGH ? 1 : 0);
  };
  switch (d::Number(in.mode)) {
    case tpp_firmware_v1_PinMode_PIN_MODE_INPUT:
      return to(TPP_HW_PIN_INPUT);
    case tpp_firmware_v1_PinMode_PIN_MODE_INPUT_PULL_UP:
      return to(TPP_HW_PIN_INPUT_PULL_UP);
    case tpp_firmware_v1_PinMode_PIN_MODE_INPUT_PULL_DOWN:
      return to(TPP_HW_PIN_INPUT_PULL_DOWN);
    case tpp_firmware_v1_PinMode_PIN_MODE_OUTPUT:
      return to(TPP_HW_PIN_OUTPUT);
    case tpp_firmware_v1_PinMode_PIN_MODE_ANALOG_INPUT:
      return able().adc ? desk_.setup_analog(in.pin) : d::kNotHere;
    case tpp_firmware_v1_PinMode_PIN_MODE_PWM_OUTPUT:
      return able().pwm
                 ? desk_.setup_pwm(in.pin, in.pwm_hz == 0 ? kDefaultPwmHz : in.pwm_hz,
                                   safe == tpp_firmware_v1_Level_LEVEL_HIGH ? 1 : 0)
                 : d::kNotHere;
    default:
      return {code::kInvalidArgument, "no such mode"};
  }
}

Ending DeviceService::write(const tpp_firmware_v1_PinWriteCommand& in) {
  if (const Ending e = ready(); !e.ok()) {
    return e;
  }
  const int level = d::Number(in.level);
  if (level != tpp_firmware_v1_Level_LEVEL_LOW &&
      level != tpp_firmware_v1_Level_LEVEL_HIGH) {
    return {code::kInvalidArgument, "no such level"};
  }
  std::uint64_t hold = PinDesk::kUntilNextWrite;
  if (in.has_hold && !d::Millis(in.hold, 3600, hold)) {
    return {code::kOutOfRange, "hold is 0 to 1 hour"};
  }
  return desk_.write(in.pin, level == tpp_firmware_v1_Level_LEVEL_HIGH ? 1 : 0, hold,
                     runner_->now());
}

Ending DeviceService::read(const tpp_firmware_v1_PinReadCommand& in,
                           tpp_firmware_v1_PinReadReply& out) const {
  if (const Ending e = ready(); !e.ok()) {
    return e;
  }
  std::int32_t level = 0;
  const Ending e = desk_.read(in.pin, level);
  if (e.ok()) {
    out.level =
        level != 0 ? tpp_firmware_v1_Level_LEVEL_HIGH : tpp_firmware_v1_Level_LEVEL_LOW;
  }
  return e;
}

Ending DeviceService::analog(const tpp_firmware_v1_AnalogReadCommand& in,
                             tpp_firmware_v1_AnalogReadReply& out) const {
  if (!able().adc) {
    return d::kNotHere;
  }
  if (const Ending e = ready(); !e.ok()) {
    return e;
  }
  return desk_.read_mv(in.pin, out.millivolts);
}

Ending DeviceService::pwm(const tpp_firmware_v1_PwmWriteCommand& in) {
  if (!able().pwm) {
    return d::kNotHere;
  }
  if (const Ending e = ready(); !e.ok()) {
    return e;
  }
  return desk_.write_pwm(in.pin, in.ratio_permille);
}

DeviceService::Able DeviceService::able() const {
  const std::uint64_t free = info_.pins.exist & ~info_.pins.refused;
  return {(info_.pins.adc & free) != 0, (info_.pins.pwm & free) != 0,
          settings_ != nullptr};
}

Ending DeviceService::watch(const tpp_firmware_v1_PinWatchCommand& in) {
  if (const Ending e = ready(); !e.ok()) {
    return e;
  }
  const Ending e =
      desk_.watch(in.pin, in.enabled, kListenerRecord, &Runner::post_c, runner_);
  if (!e.ok() || !in.enabled) {
    return e;
  }
  runner_->expect_posts(true);
  std::int32_t level = 0;  // where the watch starts: after dropped posts the pin is
                           // compared with the last level that is known
  const std::uint64_t bit = std::uint64_t{1} << in.pin;
  pins_high_ =
      desk_.read(in.pin, level).ok() && level != 0 ? pins_high_ | bit : pins_high_ & ~bit;
  pins_waiting_ &= ~bit;  // a change of an earlier watch
  return e;
}

Ending DeviceService::level(const tpp_firmware_v1_LogLevelCommand& in) {
  const int n = d::Number(in.level);
  if (n < tpp_firmware_v1_LogLevel_LOG_LEVEL_OFF ||
      n > tpp_firmware_v1_LogLevel_LOG_LEVEL_DEBUG) {
    return {code::kInvalidArgument, "no such level"};
  }
  log.set_level(static_cast<LogLevel>(n));
  return {};
}

Ending DeviceService::restart(const tpp_firmware_v1_RestartCommand& in) {
  std::uint64_t delay = 0;
  if (in.has_delay && !d::Millis(in.delay, 60, delay)) {
    return {code::kOutOfRange, "delay is 0 to 60 s"};
  }
  asked_at_ = runner_->now() + (delay < kRestartGraceMs ? kRestartGraceMs : delay);
  log.add(LogLevel::Info, "restart asked for");
  return {};
}

}  // namespace tpp::fw
