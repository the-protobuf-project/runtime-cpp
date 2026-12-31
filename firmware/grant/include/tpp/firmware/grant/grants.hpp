// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/grant/include/tpp/firmware/grant/grants.hpp grants.hpp: the grant of
 * the device (docs/grants.md): the resource grants/current, kept in the store under
 * kKeyGrant, and the feature bits it sets, which FeatureCheck reads (call_check.hpp). A
 * factory reset keeps it: a paid feature stays paid. @ingroup fw_grant */
#ifndef TPP_FIRMWARE_GRANTS_HPP_
#define TPP_FIRMWARE_GRANTS_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/firmware/grant/grant.hpp"
#include "tpp/firmware/settings/write_budget.hpp"
#include "tpp/firmware/store/store.hpp"
#include "tpp/link.hpp"

namespace tpp::fw {

/// The grant of one device: at most one, replaced as a whole. Used by the runner's task
/// only. No heap.
class Grants {
 public:
  /// Makes the grant of a device. @param store where it is kept @param budget the
  /// allowance of flash writes, shared with the settings @param self the device's id, its
  /// product and the signature check @return the grants, or InvalidArgument when self has
  /// no signature check
  static link::Result<Grants> make(Store& store, WriteBudget& budget,
                                   const GrantSelf& self);

  /// A grant that grants nothing and keeps nothing: what Result needs; make() makes real
  /// ones.
  Grants() = default;

  /// Reads the kept grant, once, at start, and checks it again: a grant that no longer
  /// verifies (another key after an update) or another device's grants nothing, and stays
  /// in the store as it is.
  void start();

  /// CreateGrant: checks grant (grant.hpp) and keeps it in place of the one before. Ok
  /// with nothing written when it is the kept one; ResourceExhausted "too often" when the
  /// write budget is spent; Unavailable "store" when the store refused. Refused, nothing
  /// changes. @param grant the 128 bytes @return the answer and its reason
  GrantVerdict create(std::span<const std::byte> grant);

  /// DeleteGrant: removes the kept grant, so no feature is granted. Ok also when there
  /// was none. @return the answer and its reason
  GrantVerdict remove();

  /// The feature bits granted now; the address stays the same for the life of the
  /// object, so a Server can read it at each call (Server::granted_by). @return the bits
  const std::uint64_t& features() const {
    return features_;
  }
  /// True while a grant is kept and grants. @return true while a grant is kept
  bool held() const {
    return held_;
  }
  /// The kept grant (zeros when none), for GetGrant. @return its 128 bytes
  std::span<const std::byte, kGrantSize> bytes() const {
    return kept_;
  }

 private:
  /// The grants of that store, budget and device. @param store the store @param budget
  /// the budget @param self the device
  Grants(Store& store, WriteBudget& budget, const GrantSelf& self)
      : store_(&store), budget_(&budget), self_(self) {}

  /// Takes one write of the budget; false when none is left. @return true when taken
  bool take_write();

  Store* store_ = nullptr;                    ///< Where the grant is kept.
  WriteBudget* budget_ = nullptr;             ///< The allowance of flash writes.
  GrantSelf self_{};                          ///< What a grant is checked with.
  std::array<std::byte, kGrantSize> kept_{};  ///< The kept grant, zeros when none.
  std::uint64_t features_ = 0;                ///< The bits it grants.
  bool held_ = false;                         ///< A grant is kept and grants.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_GRANTS_HPP_
