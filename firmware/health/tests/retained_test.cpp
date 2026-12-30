// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/tests/retained_test.cpp retained_test.cpp: the block that keeps
 * the crash count, its check value, and the crash loop rule over each reset reason.
 * @ingroup fw_health */
#include <cstring>

#include "gtest/gtest.h"
#include "tpp/firmware/health/retained.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::BootInfo;
using tpp::fw::CrashLoop;
using tpp::fw::RetainedBlock;
namespace sim = tpp::fw::sim;

namespace {
/// Reads the block that the library wrote into the simulated chip.
RetainedBlock Stored() {
  RetainedBlock b;
  std::memcpy(&b, sim::retained(), sizeof b);
  return b;
}

TEST(Retained, TheBlockIsSixteenPlainBytesWithAMagicAndACheck) {
  EXPECT_EQ(sizeof(RetainedBlock), 16u);
  sim::reset();
  CrashLoop loop;
  loop.boot(TPP_HW_RESET_POWER_ON);
  const RetainedBlock b = Stored();
  EXPECT_EQ(b.magic, tpp::fw::kRetainedMagic);
  EXPECT_TRUE(tpp::fw::RetainedValid(b));
  EXPECT_EQ(b.boots, 1u);
  EXPECT_EQ(b.crashes, 0u);
}

TEST(Retained, AnyChangedBitFailsTheCheck) {
  sim::reset();
  CrashLoop loop;
  loop.boot(TPP_HW_RESET_POWER_ON);
  loop.boot(TPP_HW_RESET_CRASH);
  const RetainedBlock good = Stored();
  ASSERT_TRUE(tpp::fw::RetainedValid(good));
  for (std::size_t bit = 0; bit < sizeof good * 8; ++bit) {
    RetainedBlock bad = good;
    reinterpret_cast<unsigned char*>(&bad)[bit / 8] ^=
        static_cast<unsigned char>(1u << (bit % 8));
    EXPECT_FALSE(tpp::fw::RetainedValid(bad)) << "bit " << bit;
  }
}

TEST(Retained, CrashesAddUpAndOtherReasonsKeepTheCount) {
  sim::reset();
  CrashLoop loop;
  EXPECT_EQ(loop.boot(TPP_HW_RESET_POWER_ON).crashes, 0u);
  EXPECT_EQ(loop.boot(TPP_HW_RESET_CRASH).crashes, 1u);
  EXPECT_EQ(loop.boot(TPP_HW_RESET_SOFTWARE).crashes, 1u);
  EXPECT_EQ(loop.boot(TPP_HW_RESET_WAKE).crashes, 1u);
  EXPECT_EQ(loop.boot(TPP_HW_RESET_UNKNOWN).crashes, 1u);
  EXPECT_EQ(loop.boot(TPP_HW_RESET_WATCHDOG).crashes, 2u);
  const BootInfo third = loop.boot(TPP_HW_RESET_BROWNOUT);
  EXPECT_EQ(third.crashes, 3u);
  EXPECT_TRUE(third.loop);
  EXPECT_FALSE(third.fresh);
  EXPECT_EQ(third.boots, 7u);
}

TEST(Retained, APowerOnOrAResetPinStartsClean) {
  for (const tpp_hw_reset reason : {TPP_HW_RESET_POWER_ON, TPP_HW_RESET_PIN}) {
    sim::reset();
    CrashLoop loop;
    loop.boot(TPP_HW_RESET_POWER_ON);
    loop.boot(TPP_HW_RESET_CRASH);
    loop.boot(TPP_HW_RESET_CRASH);
    const BootInfo info = loop.boot(reason);
    EXPECT_EQ(info.crashes, 0u);
    EXPECT_TRUE(info.fresh);
    EXPECT_FALSE(info.loop);
    EXPECT_EQ(info.boots, 1u);
  }
}

TEST(Retained, ADamagedOrNeverWrittenBlockIsACleanStartThatCountsOnlyThisCrash) {
  sim::reset();
  CrashLoop loop;
  loop.boot(TPP_HW_RESET_POWER_ON);
  loop.boot(TPP_HW_RESET_CRASH);
  loop.boot(TPP_HW_RESET_CRASH);
  sim::retained()[9] ^=
      0x10;  // one bit of the crash count's neighbour: the check no longer agrees
  const BootInfo info = loop.boot(TPP_HW_RESET_CRASH);
  EXPECT_TRUE(info.fresh);
  EXPECT_EQ(info.crashes, 1u);  // not 3: the old count is not trusted
  EXPECT_FALSE(info.loop);
  sim::power_loss();  // garbage after power off
  EXPECT_FALSE(tpp::fw::RetainedValid(Stored()));
  EXPECT_TRUE(loop.boot(TPP_HW_RESET_WATCHDOG).fresh);
}

TEST(Retained, HealthyClearsTheCountAndOneMoreLeavesRoomForOneTry) {
  sim::reset();
  CrashLoop loop;
  loop.boot(TPP_HW_RESET_POWER_ON);
  for (int i = 0; i < 3; ++i) {
    loop.boot(TPP_HW_RESET_CRASH);
  }
  loop.allow_one_more();
  EXPECT_EQ(Stored().crashes, tpp::fw::kCrashLimit - 1);
  EXPECT_TRUE(loop.boot(TPP_HW_RESET_CRASH).loop);  // the try crashed: Safe again
  loop.healthy();
  EXPECT_EQ(Stored().crashes, 0u);
  EXPECT_TRUE(tpp::fw::RetainedValid(Stored()));
  loop.note(tpp::fw::Life::Running);
  EXPECT_EQ(Stored().last_life, static_cast<std::uint8_t>(tpp::fw::Life::Running));
  EXPECT_TRUE(tpp::fw::RetainedValid(Stored()));
}

TEST(Retained, ChipWithoutARetainedBlockHasNoCrashLoopProtectionAndSaysSo) {
  sim::reset();
  sim::set_retained_size(0);
  CrashLoop loop;
  const BootInfo info = loop.boot(TPP_HW_RESET_CRASH);
  EXPECT_TRUE(info.fresh);
  EXPECT_FALSE(info.loop);
  sim::set_retained_size(8);  // too small for the block: the same
  EXPECT_TRUE(loop.boot(TPP_HW_RESET_CRASH).fresh);
}

}  // namespace
