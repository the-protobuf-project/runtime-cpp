// firmware.hpp: the firmware library of runtime-cpp in one include: the runner, the life states, the parts, the wiring table and the application base support.
// It needs the link member (tpp/link.hpp and the connection of its drivers); link never includes it.
#ifndef TPP_FIRMWARE_HPP_
#define TPP_FIRMWARE_HPP_

#include "tpp/firmware/api.h"
#include "tpp/firmware/analog_sensor.hpp"
#include "tpp/firmware/app.hpp"
#include "tpp/firmware/dimmer.hpp"
#include "tpp/firmware/fade.hpp"
#include "tpp/firmware/kept.hpp"
#include "tpp/firmware/remembered.hpp"
#include "tpp/firmware/rgb_led.hpp"
#include "tpp/firmware/runner.hpp"
#include "tpp/firmware/transport.hpp"

#endif  // TPP_FIRMWARE_HPP_
