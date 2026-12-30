// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/include/tpp/firmware/app/app_c.hpp app_c.hpp: the C++ side of
 * tpp/firmware/app/app.h, for the code a generator writes for an application in C:
 * handles on the parts and the runner, and the status of a handler. An application does
 * not include it. @ingroup fw_app */
#ifndef TPP_FIRMWARE_APP_C_HPP_
#define TPP_FIRMWARE_APP_C_HPP_

#include "tpp/firmware/parts/analog_sensor.hpp"
#include "tpp/firmware/app/app.h"
#include "tpp/firmware/parts/dimmer.hpp"
#include "tpp/firmware/settings/remembered.h"
#include "tpp/firmware/settings/remembered.hpp"
#include "tpp/firmware/parts/rgb_led.hpp"
#include "tpp/firmware/core/runner.hpp"
#include "tpp/firmware/settings/settings.hpp"

/// The functions of tpp/firmware/settings/remembered.h for one type.
struct tpp_fw_remembered_ops {
  std::uint32_t size;                            ///< The bytes of the type.
  bool text;                                     ///< It is an array of char.
  bool (*get)(const void* field, void* value);   ///< Remembered::get.
  void (*keep)(void* field, const void* value);  ///< Remembered::keep.
  void (*forget)(void* field);                   ///< Remembered::forget.
};

namespace tpp::fw {

/// The C handle on an LED; the part must outlive it. @param led the LED @return the C
/// handle
tpp_fw_led CHandle(Led& led);
/// The C handle on an RGB LED; the part must outlive it. A new kind of part adds its own
/// CHandle, so the generated code is the same for every part. @param led the LED @return
/// the C handle
tpp_fw_led CHandle(RgbLed& led);
/// The C handle on a button; the part must outlive it. @param button the button @return
/// the C handle
tpp_fw_button CHandle(Button& button);
/// The C handle on an analog sensor; the part must outlive it. @param sensor the sensor
/// @return the C handle
tpp_fw_analog CHandle(AnalogSensor& sensor);
/// The C handle on a dimmer; the part must outlive it. @param dimmer the dimmer @return
/// the C handle
tpp_fw_dimmer CHandle(Dimmer& dimmer);
/// The C handle on the setting number, which is a number or an enum; the settings must
/// outlive it. @param settings the settings @param number the field number @return the C
/// handle
tpp_fw_number_setting CNumber(Settings& settings, std::int32_t number);
/// The C handle on the setting number, which is a flag. @param settings the settings
/// @param number the field number @return the C handle
tpp_fw_flag_setting CFlag(Settings& settings, std::int32_t number);
/// The C handle on the setting number, which is bytes. @param settings the settings
/// @param number the field number @return the C handle
tpp_fw_bytes_setting CBytes(Settings& settings, std::int32_t number);
/// The functions of Remembered<T>.
template <class T>
inline constexpr tpp_fw_remembered_ops kRememberedOps{
    sizeof(T),
    std::is_array_v<T>,
    [](const void* field, void* value) {
      return static_cast<const Remembered<T>*>(field)->get(*static_cast<T*>(value));
    },
    [](void* field, const void* value) {
      static_cast<Remembered<T>*>(field)->keep(*static_cast<const T*>(value));
    },
    [](void* field) { static_cast<Remembered<T>*>(field)->forget(); },
};
/// The C handle on a value that is remembered; it must outlive the handle. @param field
/// the remembered value @return the C handle
template <class T> tpp_fw_remembered CHandle(Remembered<T>& field) {
  return {&kRememberedOps<T>, &field};
}
/// The C handle on the runner. @param runner the runner @return the C handle
tpp_fw_runner* CHandle(Runner& runner);

/// The status of a call from what its C handler returned: 0 to 16 as they are, anything
/// else (a negative Link code, say) Internal. @param result what the C handler returned
/// @return the status of a call from what its C handler returned
link::Rpc RpcOf(std::int32_t result);

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_APP_C_HPP_
