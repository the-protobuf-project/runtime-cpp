// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/api/layout_test.cc The block of one link: every array and buffer lies
 * inside the block, aligned, and none overlaps another. @ingroup link_tests */
#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"
#include "tpp/link.h"
#include "tpp/link/core/api.h"
#include "tpp/link/core/layout.h"
#include "layout_test_rig.hpp"

namespace {
TEST(Layout, DefaultsDoNotOverlap) {
  FillAndCheck(Config());
}

TEST(Layout, SmallDeviceDoesNotOverlap) {
  tpp_link_config c = Config();
  c.channels = 2;
  c.rx_slots = 1;
  c.tx_slots = 1;
  c.max_calls = 2;
  c.max_message = 256;
  FillAndCheck(c);
}

TEST(Layout, EveryChannelAndAStreamFrame) {
  TPP_SKIP_WITHOUT_STREAM();
  tpp_link_config c = Config(0);  // stream with CRC
  c.channels = 16;
  c.rx_slots = 3;
  c.tx_slots = 5;
  c.max_calls = 7;
  c.max_message = 99;
  c.mtu = 244;
  FillAndCheck(c);
}

TEST(Layout, OddMessageSizesKeepEverythingInside) {
  TPP_SKIP_WITHOUT_STREAM();
  tpp_link_config c = Config(TPP_LINK_T_ORDERED | TPP_LINK_T_INTEGRITY);
  c.max_message = 1;
  c.rx_slots = 1;
  c.tx_slots = 1;
  FillAndCheck(c);
}

// Every array of the block starts at a multiple of the pointer size, whatever the counts
// (an odd channel count used to leave 4 modulo 8).
TEST(Layout, EveryArrayStartsAtAMultipleOfThePointerSize) {
  for (std::uint32_t channels = 1; channels <= 16; ++channels) {
    for (std::uint32_t slots = 1; slots <= 4; ++slots) {
      tpp_link_config c = Config();
      c.channels = channels;
      c.rx_slots = slots;
      c.tx_slots = 5 - slots;
      c.max_calls = slots + 1;
      Link link(c);
      ASSERT_TRUE(link.ok());
      const tpp_link_kept& k = link.get()->kept;
      for (std::uint32_t off :
           {tpp_link_off_chan(), tpp_link_off_rx(&k), tpp_link_off_tx(&k),
            tpp_link_off_out(&k), tpp_link_off_in(&k), tpp_link_off_bufs(&k)}) {
        ASSERT_EQ(off % sizeof(void*), 0U) << channels << " channels";
      }
      ASSERT_EQ(reinterpret_cast<std::uintptr_t>(tpp_link_txs(link.get(), 0)) %
                    alignof(tpp_link_tx_slot),
                0U);
      ASSERT_EQ(reinterpret_cast<std::uintptr_t>(tpp_link_out(link.get(), 0)) %
                    alignof(tpp_link_call_out),
                0U);
      ASSERT_EQ(tpp_link_cfg_block_size(&k), link.block().size());
    }
  }
}

TEST(Clock, DueIsWrapAware) {
  EXPECT_TRUE(tpp_link_time_due(10U, 10U));
  EXPECT_TRUE(tpp_link_time_due(11U, 10U));
  EXPECT_FALSE(tpp_link_time_due(9U, 10U));
  EXPECT_TRUE(tpp_link_time_due(3U, 0xFFFFFFFEU));  // now has wrapped past the timer
  EXPECT_FALSE(
      tpp_link_time_due(0xFFFFFFFEU, 3U));  // the timer is 5 ms ahead across the wrap
}

TEST(Clock, AStoredTimeIsOldByItsAgeNotByAWrappedComparison) {
  EXPECT_FALSE(tpp_link_time_since(1099U, 1000U, 100U));
  EXPECT_TRUE(tpp_link_time_since(1100U, 1000U, 100U));
  EXPECT_TRUE(tpp_link_time_since(1000U + 0x80000000U, 1000U, 100U))
      << "2^31 ms old: long past, not in the future";
  EXPECT_TRUE(tpp_link_time_since(1000U + 0xC0000000U, 1000U, 100U));
}

TEST(Clock, ASetClockMovesAStoredTimeThatIsTooOldToExactly2To31Before) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  tpp_link_time_set(l, 1000);
  l->session.frame_taken = 1000;
  l->session.hello_last_taken = 1000;
  tpp_link_time_set(
      l, 1000U + 0x7FFFFFFFULL);  // under 2^31 ms later: the times are as they were
  EXPECT_EQ(l->session.frame_taken, 1000U);
  EXPECT_EQ(l->session.hello_last_taken, 1000U);
  tpp_link_time_set(l, 1000U + 0x80000000ULL);  // 2^31 ms after both
  EXPECT_EQ(tpp_link_now(l) - l->session.frame_taken, 0x80000000U);
  EXPECT_EQ(tpp_link_now(l) - l->session.hello_last_taken, 0x80000000U);
  tpp_link_time_set(
      l, 1000U + 0x80000000ULL +
             0x7FFFFFFFULL);  // and so it stays however many entry points follow
  EXPECT_EQ(tpp_link_now(l) - l->session.frame_taken, 0x80000000U);
  l->session.frame_taken = tpp_link_now(l);
  tpp_link_time_set(
      l, 1000ULL + 0xFFFFFFFFULL + 0x1'0000'0000ULL +
             50U);  // one step of 2^32 + 50 ms: the 32-bit age alone would say 50 ms
  EXPECT_EQ(tpp_link_now(l) - l->session.frame_taken, 0x80000000U);
}

TEST(Clock, AbsoluteDeadlineKeepsTheHighWord) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link_time_set(link.get(), 0x2'FFFF'FFF0ULL);
  EXPECT_EQ(tpp_link_now(link.get()), 0xFFFFFFF0U);
  EXPECT_EQ(tpp_link_time_abs(link.get(), 0xFFFFFFF8U), 0x2'FFFF'FFF8ULL);
  EXPECT_EQ(tpp_link_time_abs(link.get(), 0x00000010U),
            0x3'0000'0010ULL);  // 32 ms ahead, over the 32-bit wrap
}

}  // namespace
