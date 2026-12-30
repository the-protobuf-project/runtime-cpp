// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/src/app_c_parts.cpp app_c_parts.cpp: the button, the analog sensor
 * and the dimmer of tpp/firmware/app/app.h over the C++ parts. Each function checks its
 * pointers and calls the part; no behaviour is added here. The LEDs and the runner are in
 * app_c.cpp. @ingroup fw_app */
#include "tpp/firmware/app/app_c.hpp"

namespace tpp::fw {
namespace {

/// The part behind a C handle, or null for a NULL or an empty handle. @param b the handle
/// @return the button, or null
const Button* Of(const tpp_fw_button* b) {
  return b != nullptr ? static_cast<const Button*>(b->part) : nullptr;
}
/// The same for a sensor. @param s the handle @return the sensor, or null
AnalogSensor* Of(const tpp_fw_analog* s) {
  return s != nullptr ? static_cast<AnalogSensor*>(s->part) : nullptr;
}
/// The same for a dimmer. @param d the handle @return the dimmer, or null
Dimmer* Of(const tpp_fw_dimmer* d) {
  return d != nullptr ? static_cast<Dimmer*>(d->part) : nullptr;
}

/// The status of a part, or INVALID_ARGUMENT when there is none. @param part the part, or
/// null @return its status
template <class P> int32_t StatusOf(const P* part) {
  return part != nullptr ? part->status() : TPP_LINK_E_INVALID_ARGUMENT;
}

static_assert(TPP_FW_DIMMER_FULL == Dimmer::kFull,
              "the C value of fully on is the C++ one");

}  // namespace

// The C handle changes the button through its pointer.
// cppcheck-suppress constParameterReference
tpp_fw_button CHandle(Button& button) {
  return {&button};
}
tpp_fw_analog CHandle(AnalogSensor& sensor) {
  return {&sensor};
}
tpp_fw_dimmer CHandle(Dimmer& dimmer) {
  return {&dimmer};
}

}  // namespace tpp::fw

using tpp::fw::Of;
using tpp::fw::StatusOf;

bool tpp_fw_button_is_pressed(const tpp_fw_button* button) {
  const auto* part = Of(button);
  return part != nullptr && part->pressed();
}
int32_t tpp_fw_button_status(const tpp_fw_button* button) {
  return StatusOf(Of(button));
}

int32_t tpp_fw_analog_read(const tpp_fw_analog* sensor, uint32_t* mv) {
  auto* part = Of(sensor);
  return part != nullptr && mv != nullptr ? part->read(*mv) : TPP_LINK_E_INVALID_ARGUMENT;
}
uint32_t tpp_fw_analog_last_mv(const tpp_fw_analog* sensor) {
  const auto* part = Of(sensor);
  return part != nullptr ? part->last_mv() : 0;
}
bool tpp_fw_analog_is_valid(const tpp_fw_analog* sensor) {
  const auto* part = Of(sensor);
  return part != nullptr && part->valid();
}
int32_t tpp_fw_analog_status(const tpp_fw_analog* sensor) {
  return StatusOf(Of(sensor));
}

int32_t tpp_fw_dimmer_set(const tpp_fw_dimmer* dimmer, uint32_t value) {
  auto* part = Of(dimmer);
  return part != nullptr ? part->set(value) : TPP_LINK_E_INVALID_ARGUMENT;
}
uint32_t tpp_fw_dimmer_value(const tpp_fw_dimmer* dimmer) {
  const auto* part = Of(dimmer);
  return part != nullptr ? part->value() : 0;
}
uint32_t tpp_fw_dimmer_safe_value(const tpp_fw_dimmer* dimmer) {
  const auto* part = Of(dimmer);
  return part != nullptr ? part->safe_value() : 0;
}
int32_t tpp_fw_dimmer_status(const tpp_fw_dimmer* dimmer) {
  return StatusOf(Of(dimmer));
}
