// claim_gate.hpp: what the runner asks of the claim (claim.hpp). The runner knows only this, so a program with no claim links neither the claim nor the store.
#ifndef TPP_FIRMWARE_CLAIM_GATE_HPP_
#define TPP_FIRMWARE_CLAIM_GATE_HPP_

#include <cstdint>

#include "tpp/firmware/parts.hpp"

namespace tpp::fw {

/// Says whether the device has an owner, and when a held button gives the claim up. Every call comes on the runner's task.
class ClaimGate {
 public:
  /// True when the device was claimed. The runner asks at the end of Check, and after each round while it is Unclaimed.
  virtual bool claimed() = 0;
  /// The button that gives up the claim when it is held.
  virtual Button& button() = 0;
  /// The debounced button changed at time now, on a device that has an owner.
  virtual void pressed(bool down, std::uint64_t now) = 0;
  /// When the button has been held long enough (UINT64_MAX: it is not held).
  virtual std::uint64_t due() const = 0;
  /// The hold ended: forgets the owner. True when that is in the store, and the runner then restarts the device; false leaves the device claimed.
  virtual bool give_up() = 0;

 protected:
  /// A gate is not deleted through this type.
  ~ClaimGate() = default;
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_CLAIM_GATE_HPP_
