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

std::uint32_t Claim::hold_ms() {
  const std::uint32_t ms = store_.load_u32(kKeyClaimHold, default_hold_);
  return HoldValid(ms) ? ms : default_hold_;
}

link::Status Claim::set_hold_ms(std::uint32_t ms) { return HoldValid(ms) ? store_.save_u32(kKeyClaimHold, ms) : link::Status(link::Status::InvalidArgument); }

void Claim::pressed(bool down, std::uint64_t now) { due_ = down ? now + hold_ms() : UINT64_MAX; }

bool Claim::give_up() {
  due_ = UINT64_MAX;
  if (!store_.erase(kKeyOwner).ok()) return false;
  claimed_ = false;
  return true;
}

}  // namespace tpp::fw
