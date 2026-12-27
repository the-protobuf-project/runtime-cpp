// settings.cpp: the values of the settings: the checks, the record in the store, and what is told of a change.
#include "tpp/firmware/settings.hpp"

#include <cstring>

#include "settings_wire.hpp"

namespace tpp::fw {
namespace {
constexpr Ending kNoSetting{code::kNotFound, "no such setting"};        ///< The number is no setting.
constexpr Ending kStoreFailed{code::kInternal, "the store failed"};     ///< The chip refused to read, write or remove a value.
constexpr Ending kDamaged{code::kDataLoss, "the store is damaged"};     ///< Bytes that fail their check: the defaults hold until the next write.
constexpr SettingRow kHoldRow{kSettingClaimHold, SettingKind::Unsigned, false, kClaimHoldMinMs, kClaimHoldMaxMs, kClaimHoldMs};  ///< The library's own setting.

/// What a store that did not keep a value means for the one who asked.
Ending OfStore(link::Status st) {
  if (st.ok()) return {};
  if (st == link::Status::WouldBlock) return {code::kResourceExhausted, "the store is full"};
  if (st == link::Status::Unsupported) return {code::kUnimplemented, "no store on this device"};
  return kStoreFailed;
}
/// The default of a row.
SettingValue Default(const SettingRow& row) {
  SettingValue v;
  v.kind = row.kind;
  v.number = row.fallback;
  return v;
}
/// Checks a value from outside against a row.
Ending Check(const SettingRow& row, const SettingValue& value) {
  if (value.kind == SettingKind::None) return {code::kInvalidArgument, "no value"};
  if (value.kind != row.kind) return {code::kInvalidArgument, "wrong type of value"};
  return wire::InRange(row, value) ? Ending{} : Ending{code::kOutOfRange, "outside its range"};
}
}  // namespace

std::size_t Settings::find(std::int32_t number) const {
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    if (rows_[i].number == number) return i;
  }
  return kNone;
}

void Settings::load(bool retry) {
  if (state_ != Record::Unread && !(retry && state_ == Record::Failed)) return;
  const Loaded got = store_.load(kKeySettings, record_);
  size_ = got.ok() ? got.size : 0;
  state_ = got.found == Found::Damaged ? Record::Damaged : got.found == Found::Failed ? Record::Failed : Record::Good;
  std::size_t at = 0;
  wire::Field field;
  wire::Step step = wire::Step::Field;
  while (step == wire::Step::Field) step = wire::Next({record_, size_}, at, field);
  if (step != wire::Step::Bad) return;
  size_ = 0;  // a good check value around bytes that are no message
  state_ = Record::Damaged;
}

bool Settings::stored(const SettingRow& row, SettingValue& out) const {
  bool found = false;
  std::size_t at = 0;
  wire::Field field;
  while (wire::Next({record_, size_}, at, field) == wire::Step::Field) {
    if (field.number == static_cast<std::uint32_t>(row.number)) found = wire::Take(field, row, out);
  }
  return found;
}

SettingValue Settings::effective(const SettingRow& row) const {
  SettingValue v;
  if (stored(row, v)) return v;
  return Default(row);
}

Ending Settings::health() const {
  if (state_ == Record::Failed) return kStoreFailed;
  return state_ == Record::Damaged ? kDamaged : Ending{};
}

Ending Settings::read_hold(SettingValue& out) {
  const std::uint32_t before = store_.failures();
  out = SettingValue{};
  out.kind = SettingKind::Unsigned;
  out.number = claim_->hold_ms();
  return store_.failures() == before ? Ending{} : kDamaged;
}

SettingValue Settings::value(std::int32_t number) {
  SettingValue out;
  if (claim_ != nullptr && number == kSettingClaimHold) {
    (void)read_hold(out);
    return out;
  }
  const std::size_t at = find(number);
  if (at == kNone) return out;
  load(false);
  return effective(rows_[at]);
}

std::int32_t Settings::after(std::int32_t number) const {
  std::int32_t next = claim_ != nullptr && number < kSettingClaimHold ? kSettingClaimHold : 0;
  for (const SettingRow& r : rows_) {
    if (r.number > number && (next == 0 || r.number < next)) next = r.number;
  }
  return next;
}

bool Settings::secret(std::int32_t number) const {
  const std::size_t at = find(number);
  return at != kNone && rows_[at].secret;
}

Ending Settings::read(std::int32_t number, SettingValue& out) {
  if (claim_ != nullptr && number == kSettingClaimHold) return read_hold(out);
  const std::size_t at = find(number);
  if (at == kNone) return kNoSetting;
  if (rows_[at].secret) return {code::kPermissionDenied, "the setting is secret"};
  load(true);
  out = effective(rows_[at]);
  return health();
}

std::uint32_t Settings::build(std::size_t at, const SettingValue& value, std::span<std::byte> out) const {
  std::size_t n = 0;
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    SettingValue v = value;
    if (i != at && !stored(rows_[i], v)) continue;
    if (!wire::Put(out, n, rows_[i].number, v)) return 0;
  }
  return static_cast<std::uint32_t>(n);
}

Ending Settings::write(std::int32_t number, const SettingValue& value) {
  const bool hold = claim_ != nullptr && number == kSettingClaimHold;
  const std::size_t at = hold ? kHoldBit : find(number);
  if (at == kNone) return kNoSetting;
  if (const Ending e = Check(hold ? kHoldRow : rows_[at], value); !e.ok()) return e;
  load(true);
  const SettingValue before = this->value(number);
  if (hold) {
    if (const Ending e = OfStore(claim_->set_hold_ms(static_cast<std::uint32_t>(value.number))); !e.ok()) return e;
  } else {
    if (state_ == Record::Failed) return kStoreFailed;  // what the store holds is not known: a write would lose the other settings
    std::byte next[Store::kMaxValue];
    const std::uint32_t size = build(at, value, next);
    if (size == 0) return {code::kResourceExhausted, "the settings are too big"};
    if (const Ending e = OfStore(store_.save(kKeySettings, {next, size})); !e.ok()) {
      state_ = Record::Unread;  // the next read says what the flash holds
      return e;
    }
    std::memcpy(record_, next, size);
    size_ = size;
    state_ = Record::Good;
  }
  if (!(this->value(number) == before)) note(at, number);
  return {};
}

Ending Settings::reset() {
  std::uint64_t other = 0;  // the settings that do not have their defaults now, but the secret ones
  load(false);
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    if (!rows_[i].secret && !(effective(rows_[i]) == Default(rows_[i]))) other |= std::uint64_t{1} << i;
  }
  const std::int64_t held = claim_ != nullptr ? number(kSettingClaimHold) : 0;
  Ending e = OfStore(store_.erase(kKeySettings));
  if (!e.ok()) {
    state_ = Record::Unread;
    return e;
  }
  size_ = 0;
  state_ = Record::Good;
  if (claim_ != nullptr) {
    e = OfStore(claim_->forget_hold_ms());
    if (e.ok() && number(kSettingClaimHold) != held) other |= std::uint64_t{1} << kHoldBit;
  }
  waiting_ |= other;
  hook_(0);
  return e;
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
