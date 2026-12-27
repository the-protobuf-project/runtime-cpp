// app_c.hpp: the C++ side of tpp/firmware/app.h, for the code a generator writes for an application in C: handles on the parts and the runner, and the status of a
// handler. An application does not include it.
#ifndef TPP_FIRMWARE_APP_C_HPP_
#define TPP_FIRMWARE_APP_C_HPP_

#include "tpp/firmware/app.h"
#include "tpp/firmware/rgb_led.hpp"
#include "tpp/firmware/runner.hpp"

namespace tpp::fw {

/// The C handle on an LED; the part must outlive it.
tpp_fw_led CHandle(Led& led);
/// The C handle on an RGB LED; the part must outlive it. A new kind of part adds its own CHandle, so the generated code is the same for every part.
tpp_fw_led CHandle(RgbLed& led);
/// The C handle on the runner.
tpp_fw_runner* CHandle(Runner& runner);

/// The status of a call from what its C handler returned: 0 to 16 as they are, anything else (a negative Link code, say) Internal.
link::Rpc RpcOf(std::int32_t result);

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_APP_C_HPP_
