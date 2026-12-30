// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/include/tpp/firmware/core/claim_gate.hpp claim_gate.hpp: what the
 * runner asks of the claim (claim.hpp). The runner knows only this, so a program with no
 * claim links neither the claim nor the store. @ingroup fw_core */
#ifndef TPP_FIRMWARE_CLAIM_GATE_HPP_
#define TPP_FIRMWARE_CLAIM_GATE_HPP_

#include <cstdint>

#include "tpp/firmware/parts/parts.hpp"

namespace tpp::fw {

/// Says whether the device has an owner, and when a held button gives the claim up. Every
/// call comes on the runner's task.
class ClaimGate {
 public:
  /// True when the device was claimed. The runner asks at the end of Check, and after
  /// each round while it is Unclaimed. @return true when the device was claimed
  virtual bool claimed() = 0;
  /// Looks for an owner that could not be read before, when it is time for that. When it
  /// wants to be called again (UINT64_MAX: there is nothing to look for). @param now the
  /// time now, in ms @return when to be called again
  virtual std::uint64_t look(std::uint64_t now) = 0;
  /// True when the device has an owner whose record this firmware cannot read: the
  /// application does not run, and only the held button gives the device up. @return true
  /// when the device has an owner whose record this firmware cannot read
  virtual bool locked() const = 0;
  /// The button that gives up the claim when it is held. @return the button that gives up
  /// the claim when it is held
  virtual Button& button() = 0;
  /// The debounced button changed at time now, on a device that has an owner, one that
  /// cannot be read too (locked). @param down true when the button went down @param now
  /// the time now, in ms
  virtual void pressed(bool down, std::uint64_t now) = 0;
  /// When the button has been held long enough (UINT64_MAX: it is not held). @return when
  /// the button has been held long enough
  virtual std::uint64_t due() const = 0;
  /// The hold ended: forgets the owner. True when that is in the store, and the runner
  /// then restarts the device; false leaves the device claimed. @return true when that is
  /// in the store, false when the device stays claimed
  virtual bool give_up() = 0;

 protected:
  /// A gate is not deleted through this type.
  ~ClaimGate() = default;
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_CLAIM_GATE_HPP_
