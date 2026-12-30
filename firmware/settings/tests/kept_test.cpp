// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/tests/kept_test.cpp kept_test.cpp: a kept value over a power
 * loss, a finger on a slider, a host that never stops, a value that is forgotten, and a
 * flash that refuses. @ingroup fw_settings */
#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"
#include "tpp/hw_sim_store.hpp"

using tpp::fw::Kept;
using tpp::fw::Runner;
using tpp::fw::Store;
namespace sim = tpp::fw::sim;

namespace {
/// What is kept.
struct Pair {
  std::int32_t a = 0;  ///< One number.
  std::int32_t b = 0;  ///< Another.
};
/// A device that keeps a Pair. The chip is not reset.
struct Desk {
  std::uint64_t now = 1000;                       ///< The clock.
  Runner runner;                                  ///< The runner.
  Store store;                                    ///< The store.
  Kept<Pair> kept{store, tpp::fw::kFirstAppKey};  ///< What is tested.
  /// Starts.
  Desk() {
    (void)runner.start(now);
  }
  /// The time passes, a round every millisecond.
  void Run(std::uint32_t ms) {
    for (const std::uint64_t end = now + ms; now < end;) {
      runner.run_due(++now);
    }
  }
  /// The first number that is kept, or -1.
  int First() {
    Pair p;
    return kept.load(p) ? p.a : -1;
  }
};
/// What a device finds that starts after the power was cut.
int AfterPowerLoss() {
  sim::power_loss();
  Desk d;
  return d.First();
}

TEST(Kept, ComesBackAfterAPowerLossOnceItStoodStill) {
  sim::reset();
  {
    Desk d;
    EXPECT_EQ(d.First(), -1);
    d.kept.keep(d.runner, {7, 8});
    d.Run(1900);
    EXPECT_TRUE(d.kept.waiting());
    EXPECT_FALSE(sim::store_has(tpp::fw::kFirstAppKey));
    d.Run(200);
    EXPECT_FALSE(d.kept.waiting());
  }
  EXPECT_EQ(AfterPowerLoss(), 7);
}

TEST(Kept, AFingerOnASliderIsOneWriteAndTheSameValueIsNone) {
  sim::reset();
  Desk d;
  for (int i = 1; i <= 300; ++i) {
    d.kept.keep(d.runner, {i, 0});
    d.Run(30);
    ASSERT_EQ(sim::store_steps(), 0u);
  }
  d.Run(2100);
  const std::uint32_t one = sim::store_steps();
  EXPECT_GT(one, 0u);
  EXPECT_EQ(d.First(), 300);
  d.kept.keep(d.runner, {300, 0});
  EXPECT_FALSE(d.kept.waiting());
  d.Run(60000);
  EXPECT_EQ(sim::store_steps(), one);
}

TEST(Kept, AHostThatNeverStopsGetsOneWriteInTenSeconds) {
  sim::reset();
  Desk d;
  std::uint32_t writes = 0, last = 0;
  for (int i = 1; i <= 100; ++i) {  // 300 seconds
    d.kept.keep(d.runner, {i, 0});
    for (int k = 0; k < 3000; ++k) {
      d.Run(1);
      if (sim::store_steps() != last) {
        ++writes;
      }
      last = sim::store_steps();
    }
  }
  EXPECT_LE(writes, 31u);
  EXPECT_GE(writes, 20u);
}

TEST(Kept, IsForgottenForGood) {
  sim::reset();
  {
    Desk d;
    d.kept.keep(d.runner, {7, 8});
    d.Run(2100);
    d.kept.forget(d.runner);
    d.Run(11000);
    EXPECT_FALSE(d.kept.waiting());
  }
  EXPECT_EQ(AfterPowerLoss(), -1);
}

TEST(Kept, AFlashThatRefusesIsTriedAgain) {
  sim::reset();
  {
    Desk d;
    sim::store_refuse(TPP_LINK_E_IO);
    d.kept.keep(d.runner, {9, 0});
    d.Run(30000);
    EXPECT_TRUE(d.kept.waiting());
    sim::store_refuse(0);
    d.Run(10100);
    EXPECT_FALSE(d.kept.waiting());
  }
  EXPECT_EQ(AfterPowerLoss(), 9);
}

}  // namespace
