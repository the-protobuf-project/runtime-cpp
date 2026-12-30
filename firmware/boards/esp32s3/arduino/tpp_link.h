// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/boards/esp32s3/arduino/tpp_link.h
 * The header of the Arduino library tpp_link. A sketch includes it first: Arduino finds a
 * library by the header at the top of its src/, and every sketch has Arduino.h before its
 * own lines, whose macro F (for texts in flash) is also the name of a template parameter
 * in the C++ layer of Link. So the C++ headers that use that name are included here with
 * the macro set aside, and F("text") works again after it. An include of the same headers
 * later does nothing.
 * @ingroup fw_boards */
#ifndef TPP_LINK_ARDUINO_H_
#define TPP_LINK_ARDUINO_H_

#ifdef __cplusplus
#pragma push_macro("F")
#undef F
#include "link/drivers/conn/conn.hpp"
#include "link/drivers/conn/events.hpp"
#include "link/drivers/conn/make.hpp"
#include "tpp/link.hpp"
#pragma pop_macro("F")
#endif

#endif /* TPP_LINK_ARDUINO_H_ */
