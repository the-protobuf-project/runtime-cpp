// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/src/settings_told.cpp settings_told.cpp: what is told of a
 * change of the settings: the ones that wait to be told, and the hook of the application.
 * @ingroup fw_settings */
#include "tpp/firmware/settings/settings.hpp"

namespace tpp::fw {

void Settings::forget() {
  const NextSettings fresh(rows_, {});
  for (std::size_t i = 0; i < rows_.size();
       ++i) {  // the settings that do not have their defaults now, but the secret ones
    if (!rows_[i].secret && !(value(rows_[i].number) == fresh.value(rows_[i].number))) {
      waiting_ |= std::uint64_t{1} << i;
    }
  }
  size_ = 0;
  state_ = Record::Good;
  refused_ = false;
  hook_(0);
}

void Settings::note(std::size_t at, std::int32_t number) {
  if (at == kHoldBit || !rows_[at].secret) {
    waiting_ |= std::uint64_t{1} << at;
  }
  hook_(number);
}

std::int32_t Settings::changed() const {
  for (std::size_t i = 0; waiting_ != 0 && i < rows_.size(); ++i) {
    if ((waiting_ >> i & 1u) != 0) {
      return rows_[i].number;
    }
  }
  return waiting_ != 0 ? kSettingClaimHold : 0;
}

void Settings::told(std::int32_t number) {
  const std::size_t at = number == kSettingClaimHold ? kHoldBit : find(number);
  if (at != kNone) {
    waiting_ &= ~(std::uint64_t{1} << at);
  }
}

}  // namespace tpp::fw
