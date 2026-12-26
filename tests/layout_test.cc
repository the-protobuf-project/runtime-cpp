// The block of one link: every array and buffer lies inside the block, aligned, and none overlaps another.
#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"
#include "tests/support.h"
#include "tpp/link.h"
#include "tpp/link/core/api.h"
#include "tpp/link/core/layout.h"

namespace {

using tpp_test::Config;
using tpp_test::Link;

// Writes a distinct byte over every element and buffer through the accessors, then reads them all back.
void FillAndCheck(const tpp_link_config& cfg) {
  Link link(cfg);
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  const tpp_link_kept kept = l->kept;
  std::uint8_t* base = link.block().bytes();
  const std::uint32_t size = link.block().size();
  std::memset(base + sizeof(struct tpp_link), 0, size - sizeof(struct tpp_link));
  std::uint8_t tag = 1;
  auto stamp = [&](void* p, std::size_t n) {
    ASSERT_TRUE(static_cast<std::uint8_t*>(p) >= base && static_cast<std::uint8_t*>(p) + n <= base + size);
    std::memset(p, tag++, n);
  };
  for (std::uint32_t i = 0; i < kept.channels; ++i) stamp(tpp_link_chan(l, i), sizeof(tpp_link_channel));
  for (std::uint32_t i = 0; i <= kept.rx_slots; ++i) stamp(tpp_link_rxs(l, i), sizeof(tpp_link_rx_slot));
  for (std::uint32_t i = 0; i <= kept.tx_slots; ++i) stamp(tpp_link_txs(l, i), sizeof(tpp_link_tx_slot));
  for (std::uint32_t i = 0; i < kept.max_calls; ++i) stamp(tpp_link_out(l, i), sizeof(tpp_link_call_out));
  for (std::uint32_t i = 0; i < kept.max_calls; ++i) stamp(tpp_link_in(l, i), sizeof(tpp_link_call_in));
  stamp(tpp_link_rx_buf(l, 0), 64);
  stamp(tpp_link_tx_buf(l, 0), 64);
  for (std::uint32_t i = 1; i <= kept.rx_slots; ++i) stamp(tpp_link_rx_buf(l, i), kept.max_message);
  for (std::uint32_t i = 1; i <= kept.tx_slots; ++i) stamp(tpp_link_tx_buf(l, i), kept.max_message);
  const std::uint32_t frame = tpp_link_cfg_frame_cap(&kept);
  if (frame != 0U) stamp(tpp_link_frame_buf(l), frame);
  // Read back: each element still holds its own tag.
  tag = 1;
  auto expect = [&](const void* p, std::size_t n) {
    const auto* b = static_cast<const std::uint8_t*>(p);
    for (std::size_t i = 0; i < n; ++i) ASSERT_EQ(b[i], tag);
    ++tag;
  };
  for (std::uint32_t i = 0; i < kept.channels; ++i) expect(tpp_link_chan_c(l, i), sizeof(tpp_link_channel));
  for (std::uint32_t i = 0; i <= kept.rx_slots; ++i) expect(tpp_link_rxs_c(l, i), sizeof(tpp_link_rx_slot));
  for (std::uint32_t i = 0; i <= kept.tx_slots; ++i) expect(tpp_link_txs_c(l, i), sizeof(tpp_link_tx_slot));
  for (std::uint32_t i = 0; i < kept.max_calls; ++i) expect(tpp_link_out_c(l, i), sizeof(tpp_link_call_out));
  for (std::uint32_t i = 0; i < kept.max_calls; ++i) expect(tpp_link_in_c(l, i), sizeof(tpp_link_call_in));
  expect(tpp_link_rx_buf(l, 0), 64);
  expect(tpp_link_tx_buf(l, 0), 64);
  for (std::uint32_t i = 1; i <= kept.rx_slots; ++i) expect(tpp_link_rx_buf(l, i), kept.max_message);
  for (std::uint32_t i = 1; i <= kept.tx_slots; ++i) expect(tpp_link_tx_buf(l, i), kept.max_message);
  if (frame != 0U) expect(tpp_link_frame_buf(l), frame);
  // The last stamped byte is the last byte of the block.
  EXPECT_EQ(tpp_link_cfg_block_size(&kept), size);
  EXPECT_EQ(base[size - 1U], static_cast<std::uint8_t>(tag - 1));
  for (std::uint32_t i = 0; i < kept.channels; ++i) ASSERT_EQ(reinterpret_cast<std::uintptr_t>(tpp_link_chan(l, i)) % alignof(tpp_link_channel), 0U);
  for (std::uint32_t i = 0; i < kept.max_calls; ++i) ASSERT_EQ(reinterpret_cast<std::uintptr_t>(tpp_link_out(l, i)) % alignof(tpp_link_call_out), 0U);
}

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
  tpp_link_config c = Config(TPP_LINK_T_ORDERED | TPP_LINK_T_INTEGRITY);
  c.max_message = 1;
  c.rx_slots = 1;
  c.tx_slots = 1;
  FillAndCheck(c);
}

TEST(Clock, DueIsWrapAware) {
  EXPECT_TRUE(tpp_link_time_due(10U, 10U));
  EXPECT_TRUE(tpp_link_time_due(11U, 10U));
  EXPECT_FALSE(tpp_link_time_due(9U, 10U));
  EXPECT_TRUE(tpp_link_time_due(3U, 0xFFFFFFFEU));   // now has wrapped past the timer
  EXPECT_FALSE(tpp_link_time_due(0xFFFFFFFEU, 3U));  // the timer is 5 ms ahead across the wrap
}

TEST(Clock, AbsoluteDeadlineKeepsTheHighWord) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link_time_set(link.get(), 0x2'FFFF'FFF0ULL);
  EXPECT_EQ(tpp_link_now(link.get()), 0xFFFFFFF0U);
  EXPECT_EQ(tpp_link_time_abs(link.get(), 0xFFFFFFF8U), 0x2'FFFF'FFF8ULL);
  EXPECT_EQ(tpp_link_time_abs(link.get(), 0x00000010U), 0x3'0000'0010ULL);  // 32 ms ahead, over the 32-bit wrap
}

}  // namespace
