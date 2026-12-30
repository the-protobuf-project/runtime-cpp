// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/src/app_c_settings.cpp app_c_settings.cpp: the settings of
 * tpp/firmware/app/app.h over tpp::fw::Settings. Each function checks its pointers and
 * reads the value; no behaviour is added here. @ingroup fw_app */
#include <cstring>

#include "tpp/firmware/app/app_c.hpp"

namespace tpp::fw {
namespace {

static_assert(TPP_FW_SETTING_MAX_BYTES == SettingValue::kMaxBytes,
              "the C size of a value is the C++ one");

/// The value behind a C handle; kind None for a NULL or an empty handle. @param h the
/// handle @return the value
template <class H> SettingValue ValueOf(const H* h) {
  return h != nullptr && h->settings != nullptr
             ? static_cast<Settings*>(h->settings)
                   ->value(static_cast<std::int32_t>(h->number))
             : SettingValue{};
}

}  // namespace

tpp_fw_number_setting CNumber(Settings& settings, std::int32_t number) {
  return {&settings, number};
}
tpp_fw_flag_setting CFlag(Settings& settings, std::int32_t number) {
  return {&settings, number};
}
tpp_fw_bytes_setting CBytes(Settings& settings, std::int32_t number) {
  return {&settings, number};
}

}  // namespace tpp::fw

int64_t tpp_fw_number_setting_get(const tpp_fw_number_setting* setting) {
  return tpp::fw::ValueOf(setting).number;
}
bool tpp_fw_flag_setting_get(const tpp_fw_flag_setting* setting) {
  return tpp::fw::ValueOf(setting).number != 0;
}
tpp_fw_setting_bytes tpp_fw_bytes_setting_get(const tpp_fw_bytes_setting* setting) {
  const tpp::fw::SettingValue v = tpp::fw::ValueOf(setting);
  tpp_fw_setting_bytes out{};
  if (v.size > sizeof out.bytes) {
    return out;  // never: the settings keep no longer value
  }
  out.size = v.size;
  std::memcpy(out.bytes, v.bytes, v.size);
  return out;
}
