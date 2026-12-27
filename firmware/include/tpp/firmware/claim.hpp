// claim.hpp: the claim: a device with this option starts in the state Unclaimed, with its outputs safe and its application not started, until a host claims it.
// THE CLAIM IS A FLAG AND NO PROTECTION. It has no secret and proves nothing about who claims: the first host that reaches an unclaimed device, over any transport,
// is taken, and after the claim the flag says nothing about who may send commands. It only keeps a new device from running before somebody has set it up.
#ifndef TPP_FIRMWARE_CLAIM_HPP_
#define TPP_FIRMWARE_CLAIM_HPP_

#include <cstdint>

#include "tpp/firmware/claim_gate.hpp"
#include "tpp/firmware/hook.hpp"
#include "tpp/firmware/store.hpp"

namespace tpp::fw {

inline constexpr std::uint32_t kClaimHoldMs = 5000;      ///< How long the button is held to give up the claim, when nothing else is said.
inline constexpr std::uint32_t kClaimHoldMinMs = 1000;   ///< The shortest hold that is taken.
inline constexpr std::uint32_t kClaimHoldMaxMs = 60000;  ///< The longest hold that is taken.

/// How a claim ended.
enum class ClaimResult : std::uint8_t {
  Claimed,  ///< The device is claimed, and the flag is in the store.
  NotKept,  ///< The device is claimed and runs, but the store refused the flag: after a restart it is Unclaimed again. A broken store does not stop the board.
  Already,  ///< The device has an owner already; nothing changed.
};

/// The claim of the device: the owner flag in the store, and the button that gives it up. Give it to the runner with Runner::claim_by before start().
/// A flag that is damaged or cannot be read counts as "no owner": the device starts Unclaimed and the store counts the failure.
class Claim final : public ClaimGate {
 public:
  /// A claim whose flag is in store and which holding button gives up. hold_ms is the hold when the store has no other (set_hold_ms); one outside
  /// kClaimHoldMinMs to kClaimHoldMaxMs becomes kClaimHoldMs. Both references must outlive the claim.
  constexpr Claim(Store& store, Button& button, std::uint32_t hold_ms = kClaimHoldMs)
      : store_(store), button_(button), default_hold_(HoldValid(hold_ms) ? hold_ms : kClaimHoldMs) {}

  /// A host claims the device. The flag is in the store before this returns Claimed, so a power loss later cannot lose it.
  ClaimResult claim();
  /// The hold time now, in milliseconds: the stored setting, or the default when there is none or it is out of range. The store is read once, so a value that is damaged
  /// is one failure and not one for each question.
  std::uint32_t hold_ms();
  /// What the store had for the hold time. With retry true a store that failed is asked again.
  Found hold_found(bool retry);
  /// How many times the store failed since the start (Store::failures), for the health reply.
  std::uint32_t failures() const { return store_.failures(); }
  /// Keeps another hold time in the store; InvalidArgument outside the range, else what the store said.
  link::Status set_hold_ms(std::uint32_t ms);
  /// True when the store has a hold time.
  bool hold_kept() const { return store_.holds(kKeyClaimHold); }
  /// Forgets the stored hold time: the default of the build holds again. Ok, or what the store said.
  link::Status forget_hold_ms();
  /// Calls hook when the settings were erased and the claim could not be given up after that: the device runs on, with the defaults (settings.hpp).
  void on_wipe(const Hook<bool>& hook) { wiped_ = hook; }

  bool claimed() override;                              ///< True when the device has an owner; the store is read once.
  Button& button() override { return button_; }         ///< The button.
  void pressed(bool down, std::uint64_t now) override;  ///< Starts or ends a hold.
  std::uint64_t due() const override { return due_; }   ///< When the hold ends.
  /// The factory reset: erases the settings with their secrets, then the hold time, then the flag. In this order a power loss leaves an owned device with default settings, and
  /// never a device with no owner and the secrets of the last one. False when the store refused: the device keeps its owner. The keys of an application (kFirstAppKey) stay.
  bool give_up() override;

 private:
  /// True for a hold time in the range.
  static constexpr bool HoldValid(std::uint32_t ms) { return ms >= kClaimHoldMinMs && ms <= kClaimHoldMaxMs; }
  Store& store_;                   ///< Where the flag is.
  Button& button_;                 ///< The button that gives it up.
  std::uint32_t default_hold_;     ///< The hold time of the build.
  std::uint64_t due_ = UINT64_MAX;  ///< When the hold ends.
  Hook<bool> wiped_;               ///< Who hears that only the settings are gone.
  std::uint32_t hold_ = 0;         ///< The hold time as the store had it.
  Found hold_found_ = Found::Nothing;  ///< What the store had for it.
  bool hold_read_ = false;         ///< The store was asked for it.
  bool read_ = false;              ///< The flag was read.
  bool claimed_ = false;           ///< The device has an owner.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_CLAIM_HPP_
