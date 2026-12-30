// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/profile.h The three bad-link profiles of the soak: what each
 * direction of the link does to a unit. @ingroup link_tests */
#ifndef TPP_HOST_SOAK_PROFILE_H_
#define TPP_HOST_SOAK_PROFILE_H_

#include <cstdint>
#include <cstring>

#include "link/tests/badlink/badlink.h"

namespace tpp_soak {

/// One profile: per mille rates of each fate and the delay range.
struct Profile {
  /// Its name on the command line and in the table.
  const char* name;
  /// Probabilities in per mille: drop, repeat, reorder, delay, corrupt.
  tpp_host_bad_rates rates;
  /// A delayed unit waits delay_min_ms .. delay_max_ms.
  std::uint32_t delay_min_ms, delay_max_ms;
  /// A unit held for a reorder is released after this long when no unit follows.
  std::uint32_t hold_ms;
};

/// Number of profiles.
constexpr unsigned kProfileCount = 3;

/// The profiles: mild (1 per cent each, delay up to 50 ms), harsh (10 per cent each,
/// delay up to 300 ms), reorder-heavy (30 per cent reorder, nothing else, so BUSY from
/// out-of-order fragments is the main stress).
inline const Profile* Profiles() {
  static const Profile kAll[kProfileCount] = {
      {"mild", {10, 10, 10, 10, 10}, 1, 50, 20},
      {"harsh", {100, 100, 100, 100, 100}, 1, 300, 50},
      {"reorder-heavy", {0, 0, 300, 0, 0}, 1, 1, 20},
  };
  return kAll;
}

/// The profile with this name, or nullptr.
inline const Profile* FindProfile(const char* name) {
  for (unsigned i = 0; i < kProfileCount; ++i) {
    if (std::strcmp(Profiles()[i].name, name) == 0) {
      return &Profiles()[i];
    }
  }
  return nullptr;
}

}  // namespace tpp_soak

#endif  // TPP_HOST_SOAK_PROFILE_H_
