// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/store/tests/store_records_test.cpp store_records_test.cpp: a store that
 * refuses gives the defaults and says why, values of other versions and an unknown record
 * format, a range of keys erased with its neighbours kept, and an equal or too large
 * value. @ingroup fw_store */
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

TEST(Store, AStoreThatRefusesGivesTheDefaultsAndSaysWhy) {
  sim::reset();
  Store s;
  ASSERT_TRUE(s.save_u32(64, 5).ok());
  sim::store_refuse(TPP_LINK_E_IO);
  std::array<std::byte, 4> out = Bytes<4>(3);
  EXPECT_EQ(s.load(64, out).found, Found::Failed);
  EXPECT_TRUE(out == Bytes<4>(3));
  EXPECT_EQ(s.load_u32(64, 8), 8u);
  EXPECT_FALSE(s.save_u32(64, 6).ok());
  EXPECT_EQ(s.failures(), 3u);
  EXPECT_EQ(s.last_error(), Status::Io);
}

TEST(Store, AnOlderAndANewerValueLoadAndTheRestIsTheDefault) {
  sim::reset();
  Store s;
  ASSERT_TRUE(s.save(64, Bytes<2>(1)).ok());  // older firmware knew two bytes
  auto now = Bytes<4>(9);
  const auto got = s.load(64, now);
  EXPECT_TRUE(got.ok());
  EXPECT_EQ(got.size, 2u);
  EXPECT_EQ(now[1], std::byte{1});
  EXPECT_EQ(now[2], std::byte{9});            // the default of the new field
  ASSERT_TRUE(s.save(64, Bytes<8>(5)).ok());  // newer firmware knows eight
  EXPECT_EQ(s.load(64, now).size, 8u);
  EXPECT_TRUE(now == Bytes<4>(5));
  EXPECT_EQ(s.load_u32(64, 77), 77u);  // not a number of this size
}

TEST(Store, AnUnknownRecordFormatIsIgnoredAndKept) {
  sim::reset();
  std::byte raw[8]{std::byte{2}, std::byte{0xEE}, std::byte{1},
                   std::byte{2}};  // version 2: another layout, with its CRC at the end
  const std::uint32_t crc = tpp::fw::Crc32({raw, 4});
  for (int i = 0; i < 4; ++i) {
    raw[4 + i] = static_cast<std::byte>((crc >> (8 * i)) & 0xFFu);
  }
  ASSERT_EQ(tpp_hw_store_put(300, raw, sizeof raw), TPP_LINK_OK);
  Store s;
  std::byte out[4]{};
  EXPECT_EQ(s.load(300, out).found, Found::Newer);
  EXPECT_EQ(s.failures(), 0u);
  EXPECT_TRUE(sim::store_has(300));
}

TEST(Store, ARangeOfKeysIsFoundAndErasedAndItsNeighboursStay) {
  sim::reset();
  Store s;
  for (const std::uint32_t key : {999u, 1000u, 1999u, 2000u}) {
    ASSERT_TRUE(s.save_u32(key, key).ok());
  }
  std::uint32_t key = 0;
  EXPECT_EQ(tpp_hw_store_next(1001, 1999, &key), TPP_LINK_OK);
  EXPECT_EQ(key, 1999u);
  EXPECT_EQ(tpp_hw_store_next(1001, 1998, &key), TPP_LINK_E_NOT_FOUND);
  for (const auto& [first, last] :
       {std::pair{0u, 5u}, std::pair{6u, 5u}, std::pair{1u, 65536u}}) {
    EXPECT_EQ(tpp_hw_store_next(first, last, &key), TPP_LINK_E_INVALID_ARGUMENT);
  }
  EXPECT_EQ(s.look_range(1000, 1999), Found::Value);
  EXPECT_TRUE(s.erase_range(1000, 1999).ok() && s.erase_range(1000, 1999).ok());
  EXPECT_EQ(s.look_range(1000, 1999), Found::Nothing);
  EXPECT_TRUE(sim::store_has(999) && sim::store_has(2000));
  sim::store_refuse(TPP_LINK_E_IO);
  EXPECT_EQ(s.look_range(1000, 1999), Found::Failed);
  EXPECT_FALSE(s.erase_range(1000, 1999).ok());
}

TEST(Store, AnEqualValueIsNotWrittenAndALargeOneIsRefused) {
  sim::reset();
  Store s;
  ASSERT_TRUE(s.save(64, Bytes<Store::kMaxValue>(1)).ok());
  const std::uint32_t steps = sim::store_steps();
  ASSERT_TRUE(s.save(64, Bytes<Store::kMaxValue>(1)).ok());
  EXPECT_EQ(sim::store_steps(), steps);
  EXPECT_EQ(s.save(64, Bytes<Store::kMaxValue + 1>(1)), Status::TooLarge);
  EXPECT_EQ(tpp_hw_store_put(0, "a", 1), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_hw_store_put(65536, "a", 1), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
