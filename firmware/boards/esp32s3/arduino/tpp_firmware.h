// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/boards/esp32s3/arduino/tpp_firmware.h
 * The header of the Arduino library tpp_firmware (the device library, with tpp/hw.h over
 * the Arduino API). A sketch includes it after tpp_link.h and before "tpp/firmware.hpp"
 * and the application: see tpp_link.h, which says why the macro F of Arduino.h is set
 * aside here.
 * @ingroup fw_boards */
#ifndef TPP_FIRMWARE_ARDUINO_H_
#define TPP_FIRMWARE_ARDUINO_H_

#include "tpp_link.h"

#ifdef __cplusplus
#pragma push_macro("F")
#undef F
#include "tpp/firmware.hpp"
#include "tpp/firmware/app/app_c.hpp"
#pragma pop_macro("F")
#endif

#endif /* TPP_FIRMWARE_ARDUINO_H_ */
