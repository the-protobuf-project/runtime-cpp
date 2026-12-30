// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/testing/crash_rig.hpp crash_rig.hpp: helpers of the crash loop tests: a
 * run of the device after a restart of the chip, a crash, the retained block as the
 * library keeps it, and a device in Safe. @ingroup fw_testing */
#ifndef TPP_FIRMWARE_TESTS_CRASH_RIG_HPP_
#define TPP_FIRMWARE_TESTS_CRASH_RIG_HPP_

#include <cstring>
#include <memory>

#include "rig.hpp"

namespace tpp_fw_test {

/// One run of the device after a restart of the chip: a new rig, started. The chip keeps
/// the retained block over a warm restart.
inline std::unique_ptr<Rig<>> Boot(
    const tpp::fw::RunnerOptions& options = tpp::fw::RunnerOptions{}) {
  auto r = std::make_unique<Rig<>>(options);
  EXPECT_TRUE(r->Start());
  return r;
}
/// The block of the retained memory as the library keeps it.
inline tpp::fw::RetainedBlock Stored() {
  tpp::fw::RetainedBlock b;
  std::memcpy(&b, tpp::fw::sim::retained(), sizeof b);
  return b;
}
/// The chip crashes and starts again: pins reset, the retained block kept, the reason
/// CRASH.
inline void Crash() {
  tpp::fw::sim::crash();
  tpp::fw::sim::warm_restart();
}
/// A new chip, a power-on start and three crashes: the device that comes up is in Safe
/// (three crashes without a healthy time in between).
inline std::unique_ptr<Rig<>> EnterSafe(
    const tpp::fw::RunnerOptions& options = tpp::fw::RunnerOptions{}) {
  tpp::fw::sim::reset();
  Boot(options).reset();
  for (int i = 0; i < 3; ++i) {
    Crash();
    if (i < 2) {
      Boot(options).reset();
    }
  }
  return Boot(options);
}

}  // namespace tpp_fw_test

#endif  // TPP_FIRMWARE_TESTS_CRASH_RIG_HPP_
