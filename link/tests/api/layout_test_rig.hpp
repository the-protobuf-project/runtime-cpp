// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/api/layout_test_rig.hpp The rig of layout_test.cc: its constants,
 * types and helpers, apart from its tests. @ingroup link_tests */
#ifndef LINK_TESTS_API_LAYOUT_TEST_RIG_HPP_
#define LINK_TESTS_API_LAYOUT_TEST_RIG_HPP_

#include <cstdint>
#include <cstring>
#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"
#include "tpp/link.h"
#include "tpp/link/core/api.h"
#include "tpp/link/core/layout.h"

using tpp_test::Config;  ///< Short for tpp_test::Config.
using tpp_test::Link;    ///< Short for tpp_test::Link.

/// Writes a distinct byte over every element and buffer through the accessors, then reads
/// them all back.
inline void FillAndCheck(const tpp_link_config& cfg) {
  Link link(cfg);
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  const tpp_link_kept kept = l->kept;
  std::uint8_t* base = link.block().bytes();
  const std::uint32_t size = link.block().size();
  std::memset(base + sizeof(struct tpp_link), 0, size - sizeof(struct tpp_link));
  std::uint8_t tag = 1;
  const auto stamp = [&](void* p, std::size_t n) {
    ASSERT_TRUE(static_cast<std::uint8_t*>(p) >= base &&
                static_cast<std::uint8_t*>(p) + n <= base + size);
    std::memset(p, tag++, n);
  };
  for (std::uint32_t i = 0; i < kept.channels; ++i) {
    stamp(tpp_link_chan(l, i), sizeof(tpp_link_channel));
  }
  for (std::uint32_t i = 0; i <= kept.rx_slots; ++i) {
    stamp(tpp_link_rxs(l, i), sizeof(tpp_link_rx_slot));
  }
  for (std::uint32_t i = 0; i <= kept.tx_slots; ++i) {
    stamp(tpp_link_txs(l, i), sizeof(tpp_link_tx_slot));
  }
  for (std::uint32_t i = 0; i < kept.max_calls; ++i) {
    stamp(tpp_link_out(l, i), sizeof(tpp_link_call_out));
  }
  for (std::uint32_t i = 0; i < kept.max_calls; ++i) {
    stamp(tpp_link_in(l, i), sizeof(tpp_link_call_in));
  }
  stamp(tpp_link_rx_buf(l, 0), 64);
  stamp(tpp_link_tx_buf(l, 0), 64);
  for (std::uint32_t i = 1; i <= kept.rx_slots; ++i) {
    stamp(tpp_link_rx_buf(l, i), kept.max_message);
  }
  for (std::uint32_t i = 1; i <= kept.tx_slots; ++i) {
    stamp(tpp_link_tx_buf(l, i), kept.max_message);
  }
  const std::uint32_t frame = tpp_link_cfg_frame_cap(&kept);
  if (frame != 0U) {
    stamp(tpp_link_frame_buf(l), frame);
  }
  /// Read back: each element still holds its own tag.
  tag = 1;
  const auto expect = [&](const void* p, std::size_t n) {
    const auto* b = static_cast<const std::uint8_t*>(p);
    for (std::size_t i = 0; i < n; ++i) {
      ASSERT_EQ(b[i], tag);
    }
    ++tag;
  };
  for (std::uint32_t i = 0; i < kept.channels; ++i) {
    expect(tpp_link_chan_c(l, i), sizeof(tpp_link_channel));
  }
  for (std::uint32_t i = 0; i <= kept.rx_slots; ++i) {
    expect(tpp_link_rxs_c(l, i), sizeof(tpp_link_rx_slot));
  }
  for (std::uint32_t i = 0; i <= kept.tx_slots; ++i) {
    expect(tpp_link_txs_c(l, i), sizeof(tpp_link_tx_slot));
  }
  for (std::uint32_t i = 0; i < kept.max_calls; ++i) {
    expect(tpp_link_out_c(l, i), sizeof(tpp_link_call_out));
  }
  for (std::uint32_t i = 0; i < kept.max_calls; ++i) {
    expect(tpp_link_in_c(l, i), sizeof(tpp_link_call_in));
  }
  expect(tpp_link_rx_buf(l, 0), 64);
  expect(tpp_link_tx_buf(l, 0), 64);
  for (std::uint32_t i = 1; i <= kept.rx_slots; ++i) {
    expect(tpp_link_rx_buf(l, i), kept.max_message);
  }
  for (std::uint32_t i = 1; i <= kept.tx_slots; ++i) {
    expect(tpp_link_tx_buf(l, i), kept.max_message);
  }
  if (frame != 0U) {
    expect(tpp_link_frame_buf(l), frame);
  }
  /// The last stamped byte is the last byte of the block.
  EXPECT_EQ(tpp_link_cfg_block_size(&kept), size);
  EXPECT_EQ(base[size - 1U], static_cast<std::uint8_t>(tag - 1));
  for (std::uint32_t i = 0; i < kept.channels; ++i) {
    ASSERT_EQ(
        reinterpret_cast<std::uintptr_t>(tpp_link_chan(l, i)) % alignof(tpp_link_channel),
        0U);
  }
  for (std::uint32_t i = 0; i < kept.max_calls; ++i) {
    ASSERT_EQ(
        reinterpret_cast<std::uintptr_t>(tpp_link_out(l, i)) % alignof(tpp_link_call_out),
        0U);
  }
}

#endif  // LINK_TESTS_API_LAYOUT_TEST_RIG_HPP_
