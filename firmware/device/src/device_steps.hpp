// device_steps.hpp: the commands that a request and a step of a batch both hold: one line for each. The members have the same names and numbers in both messages, so one
// template serves both. Private to the service; device_commands.cpp is its only user, device_pins.cpp has the bodies.
#ifndef TPP_FIRMWARE_DEVICE_SRC_DEVICE_STEPS_HPP_
#define TPP_FIRMWARE_DEVICE_SRC_DEVICE_STEPS_HPP_

#include "device_rules.hpp"

namespace tpp::fw {

/// Runs the command tag of in and fills the member of out with the same number.
template <class In, class Out>
bool DeviceService::step(std::uint32_t tag, const In& in, Out& out) {
  switch (tag) {
    case tpp_firmware_v1_BatchStep_pin_setup_tag: device::Finish(out.pin_setup, setup(in.pin_setup)); return true;
    case tpp_firmware_v1_BatchStep_pin_write_tag: device::Finish(out.pin_write, write(in.pin_write)); return true;
    case tpp_firmware_v1_BatchStep_pin_read_tag: device::Finish(out.pin_read, read(in.pin_read, out.pin_read)); return true;
    case tpp_firmware_v1_BatchStep_pin_watch_tag: device::Finish(out.pin_watch, watch(in.pin_watch)); return true;
    case tpp_firmware_v1_BatchStep_log_level_tag: device::Finish(out.log_level, level(in.log_level)); return true;
    case tpp_firmware_v1_BatchStep_restart_tag: device::Finish(out.restart, restart(in.restart)); return true;
    // Known, and not done yet. To add one: write its line as above, and set served in its row of device_rules.hpp.
    case tpp_firmware_v1_BatchStep_analog_read_tag: device::Finish(out.analog_read, device::kNotHere); return true;
    case tpp_firmware_v1_BatchStep_pwm_write_tag: device::Finish(out.pwm_write, device::kNotHere); return true;
    case tpp_firmware_v1_BatchStep_setting_read_tag: device::Finish(out.setting_read, device::kNotHere); return true;
    case tpp_firmware_v1_BatchStep_setting_write_tag: device::Finish(out.setting_write, device::kNotHere); return true;
    case tpp_firmware_v1_BatchStep_settings_reset_tag: device::Finish(out.settings_reset, device::kNotHere); return true;
    default: return false;
  }
}

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_DEVICE_SRC_DEVICE_STEPS_HPP_
