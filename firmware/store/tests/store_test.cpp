// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/store/tests/store_test.cpp store_test.cpp: the store alone: a value
 * comes back after a restart, a power loss at every flash step leaves the old or the new
 * value, and damage, a full store and values of other versions give the defaults and say
 * so. The tests of the defaults, the versions, ranges and sizes of records are in
 * store_records_test.cpp. @ingroup fw_store */
#include <array>
#include <cstring>
#include <utility>

#include "gtest/gtest.h"
#include "tpp/firmware/store/store.hpp"
#include "tpp/hw_sim.hpp"
#include "tpp/hw_sim_store.hpp"

using tpp::fw::Found;
using tpp::fw::Store;
using tpp::link::Status;
namespace sim = tpp::fw::sim;

namespace {
/// N bytes of one value.
template <std::size_t N> std::array<std::byte, N> Bytes(int v) {
  std::array<std::byte, N> a;
  a.fill(static_cast<std::byte>(v));
  return a;
}

TEST(Store, ACrcOfTheKnownTextIsTheKnownNumber) {
  EXPECT_EQ(tpp::fw::Crc32(std::as_bytes(std::span("123456789", 9))), 0xCBF43926u);
}

TEST(Store, AValueSurvivesARestartAndAPowerLoss) {
  sim::reset();
  Store s;
  EXPECT_EQ(s.load_u32(70, 9), 9u);  // nothing there: the default, and no failure
  EXPECT_EQ(s.failures(), 0u);
  ASSERT_TRUE(s.save_u32(70, 0x01020304u).ok());
  sim::warm_restart();
  EXPECT_EQ(Store{}.load_u32(70, 9), 0x01020304u);
  sim::power_loss();
  EXPECT_EQ(Store{}.load_u32(70, 9), 0x01020304u);
  ASSERT_TRUE(s.erase(70).ok());
  ASSERT_TRUE(s.erase(70).ok());  // nothing to remove is fine
  EXPECT_EQ(s.load_u32(70, 9), 9u);
  sim::reset();  // a new chip
  EXPECT_FALSE(sim::store_has(70));
}

TEST(Store, APowerLossAtEveryStepLeavesTheOldOrTheNewValueAndNoOtherKeyChanges) {
  const auto was = Bytes<200>(1);
  const auto next = Bytes<200>(2);
  bool saw_old = false;
  bool saw_new = false;
  for (std::uint32_t cut = 0; cut < 64; ++cut) {
    sim::reset();
    Store s;
    ASSERT_TRUE(s.save(64, was).ok());
    ASSERT_TRUE(s.save_u32(65, 7).ok());
    sim::store_cut_after(cut);
    const bool done = s.save(64, next).ok();
    EXPECT_EQ(done, !sim::store_cut());
    sim::power_loss();
    Store after;
    auto got = Bytes<200>(0);
    ASSERT_TRUE(after.load(64, got).ok()) << "cut at " << cut;
    EXPECT_TRUE(got == was || got == next) << "cut at " << cut;
    if (done) {
      EXPECT_TRUE(got == next);
    }
    saw_old = saw_old || got == was;
    saw_new = saw_new || (got == next && !done);
    EXPECT_EQ(after.load_u32(65, 0), 7u);
    EXPECT_EQ(after.failures(), 0u);
    ASSERT_TRUE(after.save(64, was).ok());  // and the store goes on
    ASSERT_TRUE(after.load(64, got).ok());
    EXPECT_TRUE(got == was);
  }
  EXPECT_TRUE(saw_old);
  EXPECT_TRUE(
      saw_new);  // a cut after the commit: the new value although the call did not end
}

TEST(Store, APowerLossWhileRemovingLeavesTheValueOrNothing) {
  for (std::uint32_t cut = 0; cut < 32; ++cut) {
    sim::reset();
    Store s;
    ASSERT_TRUE(s.save_u32(64, 1).ok());
    sim::store_cut_after(cut);  // the change to 2 may be cut after its commit, so that
                                // two copies are there
    (void)s.save_u32(64, 2);
    (void)s.erase(64);
    const bool gone = !sim::store_cut();
    sim::power_loss();
    const std::uint32_t v = Store{}.load_u32(64, 0);
    EXPECT_TRUE(gone ? v == 0u : v <= 2u) << "cut at " << cut;
    ASSERT_TRUE(Store{}.erase(64).ok());
    EXPECT_FALSE(sim::store_has(64));
  }
}

TEST(Store, ADamagedValueGivesTheDefaultAndIsCountedAndTheNextSaveRepairsIt) {
  for (std::size_t at = 0; at < 10; ++at) {  // version, length, 4 bytes, CRC
    sim::reset();
    Store s;
    ASSERT_TRUE(s.save_u32(64, 5).ok());
    ASSERT_TRUE(sim::store_damage(64, at));
    EXPECT_EQ(s.load_u32(64, 99), 99u) << at;
    EXPECT_EQ(s.failures(), 1u) << at;
    ASSERT_TRUE(s.save_u32(64, 5).ok());
    EXPECT_EQ(s.load_u32(64, 99), 5u);
  }
}

TEST(Store, AFullStoreRefusesANewKeyKeepsTheOldOnesAndStillChangesThem) {
  sim::reset();
  sim::store_keep_room(false);
  Store s;
  for (std::uint32_t i = 0; i < sim::kStoreValues; ++i) {
    ASSERT_TRUE(s.save_u32(100 + i, i).ok());
  }
  EXPECT_EQ(s.save_u32(200, 1), Status::WouldBlock);
  EXPECT_EQ(s.failures(), 1u);
  EXPECT_EQ(s.last_error(), Status::WouldBlock);
  ASSERT_TRUE(s.save_u32(100, 42).ok());
  EXPECT_EQ(s.load_u32(100, 0), 42u);
  EXPECT_EQ(s.load_u32(107, 0), 7u);
}

}  // namespace
