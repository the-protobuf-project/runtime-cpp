// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/include/tpp/firmware.hpp firmware.hpp: the firmware library of
 * runtime-cpp in one include: the runner, the life states, the parts, the wiring table
 * and the application base support. It needs the link member (tpp/link.hpp and the
 * connection of its drivers); link never includes it. @ingroup fw_api */
#ifndef TPP_FIRMWARE_HPP_
#define TPP_FIRMWARE_HPP_

#include "tpp/firmware/app/api.h"
#include "tpp/firmware/parts/analog_sensor.hpp"
#include "tpp/firmware/app/app.hpp"
#include "tpp/firmware/app/server.hpp"
#include "tpp/firmware/parts/dimmer.hpp"
#include "tpp/firmware/effects/fade.hpp"
#include "tpp/firmware/grant/grants.hpp"
#include "tpp/firmware/settings/kept.hpp"
#include "tpp/firmware/settings/remembered.hpp"
#include "tpp/firmware/parts/rgb_led.hpp"
#include "tpp/firmware/core/runner.hpp"
#include "tpp/firmware/transport/transport.hpp"

#endif  // TPP_FIRMWARE_HPP_
