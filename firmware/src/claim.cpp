// claim.cpp: the owner flag and the hold of the button.
#include "tpp/firmware/claim.hpp"

namespace tpp::fw {
namespace {
constexpr std::byte kOwned{1};  ///< The value of the flag; any other value is no owner.
}  // namespace

bool Claim::claimed() {
  if (!read_) {
    std::byte flag{0};
    read_ = true;
    claimed_ = store_.load(kKeyOwner, {&flag, 1}).ok() && flag == kOwned;
  }
  return claimed_;
}

ClaimResult Claim::claim() {
  if (claimed()) return ClaimResult::Already;
  claimed_ = true;
  return store_.save(kKeyOwner, {&kOwned, 1}).ok() ? ClaimResult::Claimed : ClaimResult::NotKept;
}

Found Claim::hold_found(bool retry) {
  if (hold_read_ && !(retry && hold_found_ == Found::Failed)) return hold_found_;
  hold_read_ = true;
  hold_found_ = store_.load_number(kKeyClaimHold, hold_);  // a store that fails leaves the time that was known
  return hold_found_;
}

std::uint32_t Claim::hold_ms() {
  (void)hold_found(false);
  return HoldValid(hold_) ? hold_ : default_hold_;
}

link::Status Claim::set_hold_ms(std::uint32_t ms) {
  if (!HoldValid(ms)) return link::Status::InvalidArgument;
  const link::Status st = store_.save_u32(kKeyClaimHold, ms);
  hold_read_ = st.ok();
  if (st.ok()) hold_ = ms, hold_found_ = Found::Value;
  return st;
}

link::Status Claim::forget_hold_ms() {
  const link::Status st = store_.erase(kKeyClaimHold);
  hold_read_ = st.ok();
  if (st.ok()) hold_ = 0, hold_found_ = Found::Nothing;
  return st;
}

void Claim::pressed(bool down, std::uint64_t now) { due_ = down ? now + hold_ms() : UINT64_MAX; }

bool Claim::give_up() {
  due_ = UINT64_MAX;
  if (!store_.erase(kKeySettings).ok()) return false;
  if (!forget_hold_ms().ok() || !store_.erase(kKeyOwner).ok()) {
    wiped_(true);
    return false;
  }
  claimed_ = false;
  return true;
}

}  // namespace tpp::fw
