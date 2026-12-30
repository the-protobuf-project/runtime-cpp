// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/src/settings.cpp settings.cpp: the record of the settings: its
 * checks, the record in the store, and what is told of a change. The reads are in
 * settings_read.cpp. @ingroup fw_settings */
#include "tpp/firmware/settings/settings.hpp"

#include <cstring>

#include "settings_answers.hpp"
#include "settings_wire.hpp"

namespace tpp::fw {

SettingValue NextSettings::value(std::int32_t number) const {
  for (const SettingRow& row : rows_) {
    if (row.number == number) {
      return wire::Effective(record_, row);
    }
  }
  return {};
}

std::size_t Settings::find(std::int32_t number) const {
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    if (rows_[i].number == number) {
      return i;
    }
  }
  return kNone;
}

void Settings::load(bool retry) {
  if (state_ != Record::Unread && !(retry && state_ == Record::Failed)) {
    return;
  }
  const Loaded got = store_.load(kKeySettings, record_);
  if (got.found == Found::Failed) {
    state_ = Record::Failed;  // the values that were known still hold: the flash has them
                              // or the ones of a write that was cut
    return;
  }
  size_ = got.ok() ? got.size : 0;
  state_ = got.found == Found::Damaged ? Record::Damaged
           : got.found == Found::Newer ? Record::Newer
                                       : Record::Good;
  std::size_t at = 0;
  wire::Field field;
  wire::Step step = wire::Step::Field;
  while (step == wire::Step::Field) {
    step = wire::Next({record_, size_}, at, field);
  }
  if (step == wire::Step::Bad) {
    size_ = 0;  // a good check value around bytes that are no message
    state_ = Record::Damaged;
  }
  refused_ =
      size_ != 0 &&
      !allowed(
          {record_,
           size_});  // state_ is set: the application may read settings while it is asked
  if (refused_) {
    size_ = 0;  // the application cannot run with these: every setting has its default
  }
}

void Settings::again() {
  if (state_ != Record::Failed) {
    return load(false);
  }
  std::byte before[Store::kMaxValue];
  const std::uint32_t had = size_;
  std::memcpy(before, record_, sizeof before);
  load(true);
  if (state_ != Record::Failed) {
    compare({before, had});
  }
}

void Settings::compare(std::span<const std::byte> before) {
  std::uint32_t changes = 0;
  std::int32_t last = 0;
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    if (wire::Effective(before, rows_[i]) ==
        wire::Effective({record_, size_}, rows_[i])) {
      continue;
    }
    if (!rows_[i].secret) {
      waiting_ |= std::uint64_t{1} << i;
    }
    ++changes;
    last = rows_[i].number;
  }
  if (changes != 0) {
    hook_(changes == 1 ? last : 0);
  }
}

void Settings::fresh() {
  size_ = 0;
  state_ = Record::Unread;
  load(false);
  if (size_ != 0) {
    hook_(0);
  }
}

bool Settings::allowed(std::span<const std::byte> record) {
  if (ask_ == nullptr) {
    return true;
  }
  asking_ = true;
  const bool yes = ask_(app_, NextSettings(rows_, record));
  asking_ = false;
  return yes;
}

bool Settings::settled(const SettingRow& row) const {
  if (state_ != Record::Good || refused_) {
    return false;
  }
  SettingValue v;
  return wire::Stored({record_, size_}, row, v);
}

Ending Settings::health() const {
  if (state_ == Record::Failed) {
    return kStoreFailed;
  }
  if (state_ == Record::Newer) {
    return kNewer;
  }
  return state_ == Record::Damaged ? kDamaged : Ending{};
}

std::uint32_t Settings::build(std::size_t at, const SettingValue& value,
                              std::span<std::byte> out) const {
  std::size_t n = 0;
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    SettingValue v = value;
    if (i != at && !wire::Stored({record_, size_}, rows_[i], v)) {
      continue;
    }
    if (!wire::Put(out, n, rows_[i].number, v)) {
      return 0;
    }
  }
  return static_cast<std::uint32_t>(n);
}

}  // namespace tpp::fw
