// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/device/include/tpp/firmware/device_info.hpp device_info.hpp: what the
 * standard service of a device (device_service.hpp) is made with: how a peer reaches the
 * device, and what the generator knows of it. @ingroup fw_device */
#ifndef TPP_FIRMWARE_DEVICE_INFO_HPP_
#define TPP_FIRMWARE_DEVICE_INFO_HPP_

#include <cstdint>
#include <span>

#include "tpp/firmware/parts/probe.hpp"
#include "tpp/firmware/parts/wiring.hpp"
#include "tpp/firmware/pins/pin_rules.hpp"

namespace tpp::fw {

/// How a peer reaches the device over one Connection. Over a radio only reading is
/// allowed, unless the project says dev_open_radio.
enum class Reach : std::uint8_t {
  Cable,  ///< A cable, or memory in a test.
  Radio,  ///< UDP or Bluetooth: anyone in range.
};

/// What the generator knows of the device: what describe answers, and what the pin
/// commands may do.
struct DeviceInfo {
  const char* board = "";            ///< The board, at most 24 bytes.
  const char* chip = "";             ///< The chip, at most 16 bytes.
  const char* framework = "";        ///< The framework of the build, at most 16 bytes.
  const char* build = "";            ///< The board with the framework, at most 24 bytes.
  const char* version = "";          ///< The version of the firmware, at most 16 bytes.
  BoardPins pins;                    ///< The pin table of the board.
  std::span<const Wire> wiring;      ///< The wiring of the project.
  std::span<const PartProbe> parts;  ///< The parts to watch for faults, at most 32.
  bool pins_open = false;            ///< "pins: open": commands may use the free pins.
  bool open_radio = false;           ///< "dev_open_radio: true": the radio rule is off.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_DEVICE_INFO_HPP_
