// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/src/settings_read.cpp settings_read.cpp: reading a setting:
 * its value, the claim hold, the next number and whether it is secret.
 * @ingroup fw_settings */
#include "settings_answers.hpp"
#include "settings_wire.hpp"
#include "tpp/firmware/settings/settings.hpp"

namespace tpp::fw {

Ending Settings::read_hold(SettingValue& out, bool retry) {
  const std::uint32_t before = claim_->hold_ms();
  const Found found = claim_->hold_found(retry);
  if (claim_->hold_ms() != before) {
    note(kHoldBit, kSettingClaimHold);  // a write that ended with an error was kept
  }
  out = SettingValue{};
  out.kind = SettingKind::Unsigned;
  out.number = claim_->hold_ms();
  if (found == Found::Failed) {
    return kStoreFailed;
  }
  if (found == Found::Newer) {
    return kNewer;
  }
  return found == Found::Damaged ? kDamaged : Ending{};
}

SettingValue Settings::value(std::int32_t number) {
  SettingValue out;
  if (claim_ != nullptr && number == kSettingClaimHold) {
    (void)read_hold(out, false);
    return out;
  }
  const std::size_t at = find(number);
  if (at == kNone) {
    return out;
  }
  if (!open()) {
    return wire::Default(rows_[at]);
  }
  load(false);
  return wire::Effective({record_, size_}, rows_[at]);
}

std::int32_t Settings::after(std::int32_t number) const {
  std::int32_t next =
      claim_ != nullptr && number < kSettingClaimHold ? kSettingClaimHold : 0;
  for (const SettingRow& r : rows_) {
    if (r.number > number && (next == 0 || r.number < next)) {
      next = r.number;
    }
  }
  return next;
}

bool Settings::secret(std::int32_t number) const {
  const std::size_t at = find(number);
  return at != kNone && rows_[at].secret;
}

Ending Settings::read(std::int32_t number, SettingValue& out) {
  if (claim_ != nullptr && number == kSettingClaimHold) {
    return read_hold(out, true);
  }
  const std::size_t at = find(number);
  if (at == kNone) {
    return kNoSetting;
  }
  if (rows_[at].secret) {
    return {code::kPermissionDenied, "the setting is secret"};
  }
  if (!open()) {
    out = wire::Default(rows_[at]);
    return {};
  }
  again();
  out = wire::Effective({record_, size_}, rows_[at]);
  return health();
}

}  // namespace tpp::fw
