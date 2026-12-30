// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/settings/src/settings_change.cpp settings_change.cpp: a change of a setting, in this order: the checks, the application's word, the allowance of flash writes, the store, and what is told of it. Nothing
 * is changed when one of them says no. @ingroup fw_settings */
#include <cstring>

#include "settings_answers.hpp"
#include "settings_wire.hpp"
#include "tpp/firmware/settings/settings.hpp"

namespace tpp::fw {
namespace {
constexpr SettingRow kHoldRow{kSettingClaimHold, SettingKind::Unsigned, false, kClaimHoldMinMs, kClaimHoldMaxMs, kClaimHoldMs};  ///< The library's own setting.

/// What a store that did not keep a value means for the one who asked. @param st what the store said @return Ok, or what went wrong
Ending OfStore(link::Status st) {
  if (st.ok()) {
    return {};
  }
  if (st == link::Status::WouldBlock) {
    return {code::kResourceExhausted, "the store is full"};
  }
  if (st == link::Status::Unsupported) {
    return {code::kUnimplemented, "no store on this device"};
  }
  return kStoreFailed;
}
/// True for an answer that the chip gives before it writes: the store is full, or there is none. @param st what the store said @return true for WouldBlock and Unsupported
bool Untouched(link::Status st) {
  return st == link::Status::WouldBlock || st == link::Status::Unsupported;
}
/// Checks a value from outside against a row. @param row the setting @param value the value @return Ok, or what is wrong
Ending Check(const SettingRow& row, const SettingValue& value) {
  if (value.kind == SettingKind::None) {
    return {code::kInvalidArgument, "no value"};
  }
  if (value.kind != row.kind) {
    return {code::kInvalidArgument, "wrong type of value"};
  }
  return wire::InRange(row, value) ? Ending{} : Ending{code::kOutOfRange, "outside its range"};
}
}  // namespace

Ending Settings::write(std::int32_t number, const SettingValue& value) {
  if (asking_) {
    return kAsking;
  }
  if (!open()) {
    return kNotKept;
  }
  if (claim_ != nullptr && number == kSettingClaimHold) {
    return write_hold(value);
  }
  const std::size_t at = find(number);
  if (at == kNone) {
    return kNoSetting;
  }
  if (const Ending e = Check(rows_[at], value); !e.ok()) {
    return e;
  }
  again();
  if (state_ == Record::Failed) {
    return OfStore(store_.last_error());  // what the store holds is not known: a write would lose the other settings
  }
  if (state_ == Record::Newer) {
    return kNewer;
  }
  const SettingValue before = this->value(number);
  if (value == before && settled(rows_[at])) {
    return {};
  }
  std::byte next[Store::kMaxValue];
  const std::uint32_t size = build(at, value, next);
  if (size == 0) {
    return {code::kResourceExhausted, "the settings are too big"};
  }
  if (!allowed({next, size})) {
    return kRefused;
  }
  if (store_.look(kKeySettings) == Found::Failed) {
    state_ = Record::Failed;
    again();  // counts the failure of a store that does not answer
    if (state_ == Record::Failed) {
      return OfStore(store_.last_error());  // nothing was tried, so nothing is paid
    }
  }
  if (!budget_.take(1)) {
    return kTooOften;
  }
  if (const link::Status st = store_.save(kKeySettings, {next, size}); !st.ok()) {
    if (Untouched(st)) {
      budget_.give_back();
    }
    if (Untouched(st)) {
      return OfStore(st);
    }
    state_ = Record::Failed;
    again();  // the error may have come after the value
    if (state_ == Record::Failed) {
      return kUnknown;
    }
    return settled(rows_[at]) && this->value(number) == value ? Ending{} : kStoreFailed;
  }
  std::memcpy(record_, next, size);
  size_ = size;
  state_ = Record::Good;
  refused_ = false;
  if (!(this->value(number) == before)) {
    note(at, number);
  }
  return {};
}

Ending Settings::write_hold(const SettingValue& value) {
  if (const Ending e = Check(kHoldRow, value); !e.ok()) {
    return e;
  }
  SettingValue before;
  const Ending held = read_hold(before, true);
  if (held.code == kNewer.code) {
    return kNewer;
  }
  if (held.ok() && value == before && claim_->hold_kept()) {
    return {};
  }
  std::uint32_t none = 0;
  if (store_.load_number(kKeyClaimHold, none) == Found::Failed) {
    return kStoreFailed;  // nothing was tried, so nothing is paid
  }
  if (!budget_.take(1)) {
    return kTooOften;
  }
  if (const link::Status st = claim_->set_hold_ms(static_cast<std::uint32_t>(value.number)); !st.ok()) {
    if (Untouched(st)) {
      budget_.give_back();
    }
    SettingValue now;
    const Ending e = read_hold(now, true);
    if (Untouched(st)) {
      return OfStore(st);
    }
    if (claim_->hold_found(false) == Found::Failed) {
      return kUnknown;
    }
    return e.ok() && now == value ? Ending{} : kStoreFailed;
  }
  if (!(this->value(kSettingClaimHold) == before)) {
    note(kHoldBit, kSettingClaimHold);
  }
  return {};
}

Ending Settings::reset() {
  if (asking_) {
    return kAsking;
  }
  if (!open()) {
    return kNotKept;
  }
  load(false);
  const Found kept = store_.look(kKeySettings);
  const bool record = kept != Found::Nothing;
  Claim* const claim = claim_;  // one pointer for the whole reset: null, or the claim throughout
  const bool hold = claim != nullptr && claim->hold_kept();
  if (kept != Found::Failed && (record || hold) && !budget_.take(1)) {
    return kTooOften;  // both values for one; a store that does not even answer is tried for nothing
  }
  const std::int64_t held = claim != nullptr ? number(kSettingClaimHold) : 0;
  if (const link::Status st = record ? store_.erase(kKeySettings) : link::Status(); !st.ok()) {
    const Found left = store_.look(kKeySettings);
    if (left != Found::Nothing) {
      state_ = Record::Failed;  // the values that were known hold until the store answers
      return left == Found::Failed ? kUnknown : OfStore(st);
    }
  }
  Ending e = hold ? OfStore(claim->forget_hold_ms()) : Ending{};
  if (claim != nullptr && !e.ok()) {  // only the hold can fail here
    const Found left = claim->hold_found(true) == Found::Failed ? Found::Failed : store_.look(kKeyClaimHold);
    if (left == Found::Nothing) {
      e = {};
    } else if (kept == Found::Value) {
      e.text = "reset only in part";  // the product's settings are gone already
    } else if (left == Found::Failed) {
      e = kUnknown;
    }
  }
  if (hold && e.ok() && number(kSettingClaimHold) != held) {
    waiting_ |= std::uint64_t{1} << kHoldBit;
  }
  forget();
  return e;
}

void Settings::forget() {
  const NextSettings fresh(rows_, {});
  for (std::size_t i = 0; i < rows_.size(); ++i) {  // the settings that do not have their defaults now, but the secret ones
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
