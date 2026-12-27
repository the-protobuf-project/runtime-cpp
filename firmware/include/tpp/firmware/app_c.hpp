// app_c.hpp: the C++ side of tpp/firmware/app.h, for the code a generator writes for an application in C: handles on the parts and the runner, and the status of a
// handler. An application does not include it.
#ifndef TPP_FIRMWARE_APP_C_HPP_
#define TPP_FIRMWARE_APP_C_HPP_

#include "tpp/firmware/analog_sensor.hpp"
#include "tpp/firmware/app.h"
#include "tpp/firmware/dimmer.hpp"
#include "tpp/firmware/rgb_led.hpp"
#include "tpp/firmware/runner.hpp"
#include "tpp/firmware/settings.hpp"

namespace tpp::fw {

/// The C handle on an LED; the part must outlive it.
tpp_fw_led CHandle(Led& led);
/// The C handle on an RGB LED; the part must outlive it. A new kind of part adds its own CHandle, so the generated code is the same for every part.
tpp_fw_led CHandle(RgbLed& led);
/// The C handle on a button; the part must outlive it.
tpp_fw_button CHandle(Button& button);
/// The C handle on an analog sensor; the part must outlive it.
tpp_fw_analog CHandle(AnalogSensor& sensor);
/// The C handle on a dimmer; the part must outlive it.
tpp_fw_dimmer CHandle(Dimmer& dimmer);
/// The C handle on the setting number, which is a number or an enum; the settings must outlive it.
tpp_fw_number_setting CNumber(Settings& settings, std::int32_t number);
/// The C handle on the setting number, which is a flag.
tpp_fw_flag_setting CFlag(Settings& settings, std::int32_t number);
/// The C handle on the setting number, which is bytes.
tpp_fw_bytes_setting CBytes(Settings& settings, std::int32_t number);
/// The C handle on the runner.
tpp_fw_runner* CHandle(Runner& runner);

/// The status of a call from what its C handler returned: 0 to 16 as they are, anything else (a negative Link code, say) Internal.
link::Rpc RpcOf(std::int32_t result);

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_APP_C_HPP_
