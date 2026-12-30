// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/claim/src/claim.cpp claim.cpp: the owner flag and the hold of the
 * button. @ingroup fw_claim */
#include "tpp/firmware/claim/claim.hpp"

#include <algorithm>

namespace tpp::fw {
namespace {
constexpr std::byte kOwned{1};  ///< The value of the flag; any other value is no owner.
}  // namespace

Found Claim::read_flag() {
  std::byte flag{0};
  const Found found = store_.load(kKeyOwner, {&flag, 1}).found;
  owner_ = found == Found::Value && flag != kOwned ? Found::Nothing : found;
  return owner_;
}

bool Claim::claimed() {
  if (!read_) {
    read_ = true;
    claimed_ = kept_ = read_flag() == Found::Value;
  }
  return claimed_;
}

std::uint64_t Claim::look(std::uint64_t now) {
  if (owner_ != Found::Failed || kept_) {
    return UINT64_MAX;
  }
  if (look_at_ == UINT64_MAX) {
    look_at_ = now + look_wait_;
  }
  if (now < look_at_) {
    return look_at_;
  }
  look_wait_ = std::min(look_wait_ * 2, kOwnerLookMaxMs);
  look_at_ = now + look_wait_;
  if (store_.look(kKeyOwner) == Found::Failed) {
    return look_at_;  // still silent: that is one failure, counted at the start, and not
                      // one for each look
  }
  const Found flag = read_flag();
  if (flag == Found::Value) {
    keep();
  }
  return flag == Found::Failed ? look_at_ : UINT64_MAX;
}

void Claim::keep() {
  owner_ = Found::Value;
  claimed_ = kept_ = true;
  hold_read_ = false;
  hold_ = 0;
  wiped_(false);
  remembered_(true);
}

Found Claim::clean() {
  for (const std::uint32_t key : {static_cast<std::uint32_t>(kKeySettings),
                                  static_cast<std::uint32_t>(kKeyClaimHold)}) {
    if (store_.erase(key).ok()) {
      continue;
    }
    if (const Found left = store_.look(key); left != Found::Nothing) {
      return left;
    }
  }
  if (store_.erase_range(kFirstRememberedKey, kLastRememberedKey).ok()) {
    return Found::Nothing;
  }
  return store_.look_range(kFirstRememberedKey, kLastRememberedKey);
}

ClaimResult Claim::claim() {
  if (kept()) {
    return ClaimResult::Already;
  }
  const Found flag = read_flag();
  if (flag == Found::Value) {  // it could not be read before
    keep();
    return ClaimResult::Already;
  }
  if (flag == Found::Newer) {
    return ClaimResult::Foreign;
  }
  claimed_ = claimed_ || flag == Found::Failed;
  if (flag == Found::Failed) {
    return ClaimResult::NotKept;  // there may be an owner: nothing is erased, and the
                                  // device runs with the defaults
  }
  const Found left = clean();
  if (left == Found::Value) {
    return ClaimResult::NotClean;
  }
  claimed_ = true;
  if (left != Found::Nothing) {
    return ClaimResult::NotKept;  // nobody can say what is there: no flag is written, so
                                  // the next claim erases it
  }
  if (!store_.save(kKeyOwner, {&kOwned, 1}).ok()) {
    return ClaimResult::NotKept;
  }
  keep();
  return ClaimResult::Claimed;
}

Found Claim::hold_found(bool retry) {
  if (!kept() && !locked()) {
    return Found::Nothing;
  }
  if (hold_read_ && !(retry && hold_found_ == Found::Failed)) {
    return hold_found_;
  }
  hold_read_ = true;
  std::uint32_t ms = 0;
  hold_found_ = store_.load_number(kKeyClaimHold, ms);
  if (hold_found_ != Found::Failed) {
    hold_ = ms;  // a store that fails leaves the time that was known
  }
  return hold_found_;
}

std::uint32_t Claim::hold_ms() {
  (void)hold_found(false);
  return (kept() || locked()) && HoldValid(hold_) ? hold_ : default_hold_;
}

link::Status Claim::set_hold_ms(std::uint32_t ms) {
  if (!HoldValid(ms)) {
    return link::Status::InvalidArgument;
  }
  const link::Status st = store_.save_u32(kKeyClaimHold, ms);
  if (st.ok()) {
    hold_ = ms, hold_found_ = Found::Value;
  } else {
    hold_found_ =
        Found::Failed;  // the time that was known holds until the store is read again
  }
  hold_read_ = true;
  return st;
}

link::Status Claim::forget_hold_ms() {
  const link::Status st = store_.erase(kKeyClaimHold);
  if (st.ok()) {
    hold_ = 0, hold_found_ = Found::Nothing;
  } else {
    hold_found_ = Found::Failed;
  }
  hold_read_ = true;
  return st;
}

void Claim::pressed(bool down, std::uint64_t now) {
  due_ = down ? now + hold_ms() : UINT64_MAX;
}

bool Claim::give_up() {
  due_ = UINT64_MAX;
  if (!store_.erase(kKeySettings).ok()) {
    return false;
  }
  if (!store_.erase_range(kFirstRememberedKey, kLastRememberedKey).ok() ||
      !forget_hold_ms().ok() || !store_.erase(kKeyOwner).ok()) {
    wiped_(true);
    kept_ = claimed_ && store_.look(kKeyOwner) ==
                            Found::Value;  // else a restart may find no owner: nothing
                                           // may be written until a claim is kept
    remembered_(kept_);
    return false;
  }
  claimed_ = kept_ = false;
  owner_ = Found::Nothing;
  remembered_(false);  // a value that waited is not written any more
  return true;
}

}  // namespace tpp::fw
