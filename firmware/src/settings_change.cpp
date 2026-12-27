// settings_change.cpp: a change of a setting, in this order: the checks, the application's word, the allowance of flash writes, the store, and what is told of it. Nothing
// is changed when one of them says no.
#include <cstring>

#include "settings_answers.hpp"
#include "settings_wire.hpp"
#include "tpp/firmware/settings.hpp"

namespace tpp::fw {
namespace {
constexpr SettingRow kHoldRow{kSettingClaimHold, SettingKind::Unsigned, false, kClaimHoldMinMs, kClaimHoldMaxMs, kClaimHoldMs};  ///< The library's own setting.

/// What a store that did not keep a value means for the one who asked.
Ending OfStore(link::Status st) {
  if (st.ok()) return {};
  if (st == link::Status::WouldBlock) return {code::kResourceExhausted, "the store is full"};
  if (st == link::Status::Unsupported) return {code::kUnimplemented, "no store on this device"};
  return kStoreFailed;
}
/// Checks a value from outside against a row.
Ending Check(const SettingRow& row, const SettingValue& value) {
  if (value.kind == SettingKind::None) return {code::kInvalidArgument, "no value"};
  if (value.kind != row.kind) return {code::kInvalidArgument, "wrong type of value"};
  return wire::InRange(row, value) ? Ending{} : Ending{code::kOutOfRange, "outside its range"};
}
}  // namespace

Ending Settings::write(std::int32_t number, const SettingValue& value) {
  if (asking_) return kAsking;
  if (claim_ != nullptr && number == kSettingClaimHold) return write_hold(value);
  const std::size_t at = find(number);
  if (at == kNone) return kNoSetting;
  if (const Ending e = Check(rows_[at], value); !e.ok()) return e;
  load(true);
  if (state_ == Record::Failed) return kStoreFailed;  // what the store holds is not known: a write would lose the other settings
  if (state_ == Record::Newer) return kNewer;
  const SettingValue before = this->value(number);
  if (value == before && settled(rows_[at])) return {};
  std::byte next[Store::kMaxValue];
  const std::uint32_t size = build(at, value, next);
  if (size == 0) return {code::kResourceExhausted, "the settings are too big"};
  if (!allowed({next, size})) return kRefused;
  if (!budget_.take(1)) return kTooOften;
  if (const Ending e = OfStore(store_.save(kKeySettings, {next, size})); !e.ok()) {
    state_ = Record::Unread;  // the next read says what the flash holds
    return e;
  }
  std::memcpy(record_, next, size);
  size_ = size;
  state_ = Record::Good;
  refused_ = false;
  if (!(this->value(number) == before)) note(at, number);
  return {};
}

Ending Settings::write_hold(const SettingValue& value) {
  if (const Ending e = Check(kHoldRow, value); !e.ok()) return e;
  SettingValue before;
  const Ending held = read_hold(before, true);
  if (held.code == kNewer.code) return kNewer;
  if (held.ok() && value == before && claim_->hold_kept()) return {};
  if (!budget_.take(1)) return kTooOften;
  if (const Ending e = OfStore(claim_->set_hold_ms(static_cast<std::uint32_t>(value.number))); !e.ok()) return e;
  if (!(this->value(kSettingClaimHold) == before)) note(kHoldBit, kSettingClaimHold);
  return {};
}

Ending Settings::reset() {
  if (asking_) return kAsking;
  load(false);
  if (!allowed({})) return kRefused;
  const bool record = store_.holds(kKeySettings);
  const bool hold = claim_ != nullptr && claim_->hold_kept();
  if (!budget_.take((record ? 1u : 0u) + (hold ? 1u : 0u))) return kTooOften;
  const std::int64_t held = claim_ != nullptr ? number(kSettingClaimHold) : 0;
  if (const Ending e = record ? OfStore(store_.erase(kKeySettings)) : Ending{}; !e.ok()) {
    state_ = Record::Unread;
    return e;
  }
  Ending e = hold ? OfStore(claim_->forget_hold_ms()) : Ending{};
  if (!e.ok() && record) e.text = "reset only in part";  // the product's settings are gone already
  if (hold && e.ok() && number(kSettingClaimHold) != held) waiting_ |= std::uint64_t{1} << kHoldBit;
  forget();
  return e;
}

void Settings::forget() {
  const NextSettings fresh(rows_, {});
  for (std::size_t i = 0; i < rows_.size(); ++i) {  // the settings that do not have their defaults now, but the secret ones
    if (!rows_[i].secret && !(value(rows_[i].number) == fresh.value(rows_[i].number))) waiting_ |= std::uint64_t{1} << i;
  }
  size_ = 0;
  state_ = Record::Good;
  refused_ = false;
  hook_(0);
}

void Settings::note(std::size_t at, std::int32_t number) {
  if (at == kHoldBit || !rows_[at].secret) waiting_ |= std::uint64_t{1} << at;
  hook_(number);
}

std::int32_t Settings::changed() const {
  for (std::size_t i = 0; waiting_ != 0 && i < rows_.size(); ++i) {
    if ((waiting_ >> i & 1u) != 0) return rows_[i].number;
  }
  return waiting_ != 0 ? kSettingClaimHold : 0;
}

void Settings::told(std::int32_t number) {
  const std::size_t at = number == kSettingClaimHold ? kHoldBit : find(number);
  if (at != kNone) waiting_ &= ~(std::uint64_t{1} << at);
}

}  // namespace tpp::fw
