// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/claim/include/tpp/firmware/claim/claim.hpp claim.hpp: the claim: a
 * device with this option starts in the state Unclaimed, with its outputs safe and its
 * application not started, until a host claims it. THE CLAIM IS A FLAG AND NO PROTECTION.
 * It has no secret and proves nothing about who claims: the first host that reaches an
 * unclaimed device, over any transport, is taken, and after the claim the flag says
 * nothing about who may send commands. It only keeps a new device from running before
 * somebody has set it up. @ingroup fw_claim */
#ifndef TPP_FIRMWARE_CLAIM_HPP_
#define TPP_FIRMWARE_CLAIM_HPP_

#include <cstdint>

#include "tpp/firmware/core/claim_gate.hpp"
#include "tpp/firmware/common/hook.hpp"
#include "tpp/firmware/store/store.hpp"

namespace tpp::fw {

/// How long the button is held to give up the claim, when nothing else is said.
inline constexpr std::uint32_t kClaimHoldMs = 5000;
/// The shortest hold that is taken.
inline constexpr std::uint32_t kClaimHoldMinMs = 1000;
/// The longest hold that is taken.
inline constexpr std::uint32_t kClaimHoldMaxMs = 60000;
/// The first wait before a flag that could not be read is read again; each next wait is
/// twice as long,
inline constexpr std::uint32_t kOwnerLookMs = 5'000;
/// up to this one, 10 minutes.
inline constexpr std::uint32_t kOwnerLookMaxMs = 600'000;

/// How a claim ended.
enum class ClaimResult : std::uint8_t {
  Claimed,  ///< The device is claimed, and the flag is in the store.
  /// The device is claimed and runs with the defaults, but the store failed: after a
  /// restart it is Unclaimed again, and no setting can be changed. Another
  NotKept,
  ///< claim tries it again. A broken store does not stop the board.
  Already,  ///< The device has an owner already; nothing changed.
  /// Refused: the device has an owner, in a record of a newer firmware that this one
  /// cannot read. Nothing changed.
  Foreign,
  /// Refused: the store has settings or remembered values of an earlier owner and does
  /// not erase them. The device has no owner.
  NotClean,
};

/// The claim of the device: the owner flag in the store, and the button that gives it up.
/// Give it to the runner with Runner::claim_by before start(). A flag that is damaged
/// counts as "no owner": the device starts Unclaimed and the store counts the failure. A
/// flag that cannot be read says nothing: the device starts Unclaimed too, reads it again
/// by itself (look), and goes on as its owner's device when there is one. Until then the
/// button does nothing. A flag of a newer firmware is an owner (locked): the device stays
/// Unclaimed, no claim is taken, and the held button is the way out. A claim always
/// starts clean: what an earlier owner left in the settings and the remembered values is
/// erased before the flag is written, and until the flag is in the store the settings
/// give their defaults and take no change. So no new owner gets the values of another
/// one, whatever fails and whenever the power goes.
class Claim final : public ClaimGate {
 public:
  /// A claim whose flag is in store and which holding button gives up. hold_ms is the
  /// hold when the store has no other (set_hold_ms); one outside kClaimHoldMinMs to
  /// kClaimHoldMaxMs becomes kClaimHoldMs. Both references must outlive the claim.
  /// @param store the store of the flag @param button the button that gives the claim up
  /// @param hold_ms the hold time when the store has none
  constexpr Claim(Store& store, Button& button, std::uint32_t hold_ms = kClaimHoldMs)
      : store_(store),
        button_(button),
        default_hold_(HoldValid(hold_ms) ? hold_ms : kClaimHoldMs) {}

  /// A host claims the device. The flag is read again first: a device that turns out to
  /// have an owner keeps it (Already). Then the settings, the hold time and the
  /// remembered values are erased, and then the flag is written. It is in the store
  /// before this returns Claimed, so a power loss later cannot lose it. @return what the
  /// claim did: Claimed, Already, or why it failed
  ClaimResult claim();
  /// The hold time now, in milliseconds: the stored setting, or the default when there is
  /// none or it is out of range. The store is read once, so a value that is damaged is
  /// one failure and not one for each question. @return the hold time now, in
  /// milliseconds
  std::uint32_t hold_ms();
  /// What the store had for the hold time. With retry true a store that failed is asked
  /// again. @param retry true to ask a store that failed again @return what the store had
  /// for the hold time
  Found hold_found(bool retry);
  /// How many times the store failed since the start (Store::failures), for the health
  /// reply. @return how many times the store failed since the start
  std::uint32_t failures() const {
    return store_.failures();
  }
  /// Keeps another hold time in the store; InvalidArgument outside the range, else what
  /// the store said. @param ms the hold time, in ms @return Ok, InvalidArgument, or what
  /// the store said
  link::Status set_hold_ms(std::uint32_t ms);
  /// True when the store has a hold time. @return true when the store has a hold time
  bool hold_kept() const {
    return store_.holds(kKeyClaimHold);
  }
  /// Forgets the stored hold time: the default of the build holds again. Ok, or what the
  /// store said. @return Ok, or what the store said
  link::Status forget_hold_ms();
  /// True when the device has an owner and the flag is in the store: only then the stored
  /// settings count and can be changed. @return true when the device has an owner and the
  /// flag is in the store
  bool kept() {
    return claimed() && kept_;
  }
  /// Calls hook(true) when the settings were erased and the claim could not be given up
  /// after that: the device runs on, with the defaults (settings.hpp); and hook(false)
  /// when the settings in the store count from now on, and what was known of them does
  /// not. @param hook the hook
  void on_wipe(const Hook<bool>& hook) {
    wiped_ = hook;
  }

  /// Calls hook when the remembered values changed owner (Remembered::follow): with true
  /// when those in the store count from now on, and with false when they do not. The
  /// generated base sets it when the product has the message Remembered. @param hook the
  /// hook
  void on_remembered(const Hook<bool>& hook) {
    remembered_ = hook;
  }

  /// True when the device has an owner; the store is read once. @return true when the
  /// device has an owner
  bool claimed() override;
  /// Reads a flag again that could not be read, after kOwnerLookMs and then ever more
  /// rarely. It counts no further failure. @param now the time now, in ms @return when to
  /// look again
  std::uint64_t look(std::uint64_t now) override;
  /// True when a newer firmware wrote the flag. @return true when a newer firmware wrote
  /// the flag
  bool locked() const override {
    return owner_ == Found::Newer && !claimed_;
  }
  /// The button. @return the button
  Button& button() override {
    return button_;
  }
  /// Starts or ends a hold. @param down true when the button went down @param now the
  /// time now, in ms
  void pressed(bool down, std::uint64_t now) override;
  /// When the hold ends. @return when the hold ends
  std::uint64_t due() const override {
    return due_;
  }
  /// The factory reset: erases the settings with their secrets, then every remembered
  /// value (keys 1000 to 1999, also of fields that this firmware has no more), then the
  /// hold time, then the flag. In this order a power loss leaves an owned device with
  /// default settings, and never a device with no owner and the secrets of the last one.
  /// False when the store refused: the device keeps its owner. The other keys of an
  /// application (kFirstAppKey) stay. @return true when the owner is forgotten in the
  /// store, false when the store refused
  bool give_up() override;

 private:
  /// True for a hold time in the range. @param ms the hold time @return true when it is
  /// in the range
  static constexpr bool HoldValid(std::uint32_t ms) {
    return ms >= kClaimHoldMinMs && ms <= kClaimHoldMaxMs;
  }
  /// Reads the flag into owner_: Value when it says that the device has an owner. @return
  /// what was found
  Found read_flag();
  /// Erases what an earlier owner left. Nothing when it is gone, Value when something
  /// stays, Failed when the store cannot say. @return Nothing, Value or Failed
  Found clean();
  /// The flag is in the store: the settings there count from now on.
  void keep();
  Store& store_;                    ///< Where the flag is.
  Button& button_;                  ///< The button that gives it up.
  std::uint32_t default_hold_;      ///< The hold time of the build.
  std::uint64_t due_ = UINT64_MAX;  ///< When the hold ends.
  Hook<bool> wiped_;                ///< Who hears what became of the settings.
  /// Who hears what became of the remembered values.
  Hook<bool> remembered_;
  std::uint32_t hold_ = 0;                  ///< The hold time as the store had it.
  Found hold_found_ = Found::Nothing;       ///< What the store had for it.
  bool hold_read_ = false;                  ///< The store was asked for it.
  bool read_ = false;                       ///< The flag was read.
  Found owner_ = Found::Nothing;            ///< What the store had for the flag.
  std::uint32_t look_wait_ = kOwnerLookMs;  ///< The wait before the next look.
  /// When that is; UINT64_MAX before the first round.
  std::uint64_t look_at_ = UINT64_MAX;
  bool claimed_ = false;  ///< The device has an owner.
  bool kept_ = false;     ///< The flag is in the store.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_CLAIM_HPP_
