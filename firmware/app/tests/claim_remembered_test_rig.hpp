// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/app/tests/claim_remembered_test_rig.hpp The rig of claim_remembered_test.cpp: its constants, types and helpers, apart from its tests. @ingroup fw_app */
#ifndef FIRMWARE_APP_TESTS_CLAIM_REMEMBERED_TEST_RIG_HPP_
#define FIRMWARE_APP_TESTS_CLAIM_REMEMBERED_TEST_RIG_HPP_

#include <optional>
#include "app_c_remembered_owner.h"
#include "settings_rig.hpp"
#include "tpp/firmware.hpp"
#include "tpp/firmware/app/app_c.hpp"

using namespace settings_test;
using tpp::fw::ClaimResult;          ///< Short for tpp::fw::ClaimResult.
using tpp::fw::kFirstRememberedKey;  ///< Short for tpp::fw::kFirstRememberedKey.
using tpp::fw::kKeyOwner;            ///< Short for tpp::fw::kKeyOwner.
using tpp::fw::kLastRememberedKey;   ///< Short for tpp::fw::kLastRememberedKey.

constexpr std::uint32_t kGone = 1500;     ///< The key of a field that an older firmware had.
constexpr std::uint32_t kOutside = 2000;  ///< A key of the application itself.
constexpr std::byte kOne{1};              ///< Its value.

/// A program that starts on the flash as it is, joined as the generated base does it.
struct Device {
  std::uint64_t now = 1000;                                                                               ///< The clock.
  tpp::fw::Runner runner;                                                                                 ///< The runner.
  tpp::fw::Store store;                                                                                   ///< The store.
  tpp::fw::Button button{tpp::fw::Wire{"key", 5, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false}};  ///< The button.
  tpp::fw::Claim claim{store, button};                                                                    ///< The claim.
  tpp::fw::Remembered<std::int32_t> speed{store, kFirstRememberedKey + 1, 7};                             ///< A number.
  tpp::fw::Remembered<char[9]> label{store, kFirstRememberedKey + 2, 8};                                  ///< A text.
  keeper c{tpp::fw::CHandle(speed), tpp::fw::CHandle(label)};                                             ///< The owner in C.
  /// Joins the parts and starts.
  Device() {
    claim.on_remembered(tpp::fw::Hook<bool>([this](bool counts) { speed.follow(counts), label.follow(counts); }));
    speed.load(runner, claim.kept());
    label.load(runner, claim.kept());
    (void)runner.start(now);
  }
  /// The time passes.
  void run(std::uint32_t ms) {
    for (const std::uint64_t end = now + ms; now < end;) {
      runner.run_due(++now);
    }
  }
  /// True when neither value is there, in C++ and in C.
  bool none() const {
    std::int32_t n = 0;
    char text[9];
    return !speed.get(n) && !label.get(text) && keeper_speed(&c) == -1 && !tpp_fw_remembered_get(&c.label, text, sizeof text);
  }
};
/// True when the flash has no remembered value.
inline bool FlashClean() {
  return tpp::fw::Store{}.look_range(kFirstRememberedKey, kLastRememberedKey) == tpp::fw::Found::Nothing;
}
/// The flash of an owned device: two values, one of a field that is gone, one of the application itself. With orphan the owner flag is lost.
inline void Owned(bool orphan) {
  sim::reset();
  Device d;
  EXPECT_EQ(d.claim.claim(), ClaimResult::Claimed);
  EXPECT_EQ(keeper_keep(&d.c, 3, "old"), 0);
  d.run(2100);
  EXPECT_FALSE(d.speed.waiting() || d.label.waiting());
  EXPECT_TRUE(d.store.save(kGone, {&kOne, 1}).ok() && d.store.save(kOutside, {&kOne, 1}).ok());
  if (orphan) {
    EXPECT_TRUE(d.store.erase(kKeyOwner).ok());
  }
  sim::power_loss();
}
/// The next start after a reset or a claim that was cut or failed: a device with no owner uses nothing, and its next owner gets nothing.
inline void Next() {
  sim::power_loss();
  Device d;
  if (!d.claim.claimed()) {
    EXPECT_TRUE(d.none());
    EXPECT_EQ(d.claim.claim(), ClaimResult::Claimed);
    EXPECT_TRUE(d.none() && FlashClean());
  }
  EXPECT_TRUE(sim::store_has(kOutside));
  EXPECT_EQ(keeper_keep(&d.c, 4, "new"), 0);
  d.run(12000);
  EXPECT_FALSE(d.speed.waiting() || d.label.waiting());
  const Device again;
  EXPECT_EQ(keeper_speed(&again.c), 4);
}

#endif  // FIRMWARE_APP_TESTS_CLAIM_REMEMBERED_TEST_RIG_HPP_
