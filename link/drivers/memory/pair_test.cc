// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/pair_test.cc The in-memory pair: order, capacity, facts,
 * boundaries and stream mode, bounds. @ingroup link_memory */
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/memory/pair.h"
#include "link/tests/support/host.h"

namespace {

using host_test::Bytes;
using host_test::Guarded;
using host_test::MakeUnit;

constexpr std::uint32_t kDatagram = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY |
                                    TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;

// A pair with the given slots per direction, in its own memory.
struct Fixture {
  Fixture(std::uint32_t slots, std::uint32_t mtu, std::uint32_t flags,
          std::uint32_t unit_max = 0)
      : ab(static_cast<std::size_t>(
            TPP_HOST_QUEUE_MEM(slots, unit_max != 0 ? unit_max : mtu))),
        ba(ab.size()) {
    tpp_host_pair_config c = {};
    c.mtu = mtu;
    c.flags = flags;
    c.unit_max = unit_max;
    c.mem_ab = ab.data();
    c.mem_ab_len = static_cast<std::uint32_t>(ab.size());
    c.mem_ba = ba.data();
    c.mem_ba_len = static_cast<std::uint32_t>(ba.size());
    EXPECT_EQ(tpp_host_pair_init(&pair, &c), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_pair_ops(&pair, 0, &a), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_pair_ops(&pair, 1, &b), TPP_LINK_OK);
  }
  std::int32_t Send(const tpp_link_transport_ops& o, const Bytes& u) const {
    return o.send(o.user, u.data(), static_cast<std::uint32_t>(u.size()));
  }
  std::int32_t Recv(const tpp_link_transport_ops& o, Guarded& g,
                    std::uint32_t& len) const {
    return o.receive(o.user, g.data(), static_cast<std::uint32_t>(g.size()), &len);
  }
  Bytes ab, ba;
  tpp_host_pair pair = {};
  tpp_link_transport_ops a = {}, b = {};
};

TEST(Pair, UnitsArriveInOrderAndWhole) {
  const Fixture f(8, 64, kDatagram);
  const std::size_t lens[] = {1, 20, 64, 5, 33};
  for (std::uint32_t i = 0; i < 5; i++) {
    EXPECT_EQ(f.Send(f.a, MakeUnit(i, lens[i] < 4 ? 4 : lens[i])), TPP_LINK_OK);
  }
  Guarded g(64);
  for (std::uint32_t i = 0; i < 5; i++) {
    std::uint32_t len = 99;
    ASSERT_EQ(f.Recv(f.b, g, len), TPP_LINK_OK);
    EXPECT_EQ(g.Copy(len), MakeUnit(i, lens[i] < 4 ? 4 : lens[i]));
  }
  std::uint32_t len = 99;
  EXPECT_EQ(f.Recv(f.b, g, len), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);
  EXPECT_TRUE(g.intact());
}

TEST(Pair, DirectionsAreIndependent) {
  const Fixture f(2, 32, kDatagram);
  EXPECT_EQ(f.Send(f.a, MakeUnit(1, 8)), TPP_LINK_OK);
  EXPECT_EQ(f.Send(f.b, MakeUnit(2, 9)), TPP_LINK_OK);
  Guarded g(32);
  std::uint32_t len = 0;
  ASSERT_EQ(f.Recv(f.a, g, len), TPP_LINK_OK);
  EXPECT_EQ(g.Copy(len), MakeUnit(2, 9));
  ASSERT_EQ(f.Recv(f.b, g, len), TPP_LINK_OK);
  EXPECT_EQ(g.Copy(len), MakeUnit(1, 8));
}

TEST(Pair, FullQueueSaysWouldBlockAndFreesOnReceive) {
  const Fixture f(3, 40, kDatagram);
  for (std::uint32_t i = 0; i < 3; i++) {
    EXPECT_EQ(f.Send(f.a, MakeUnit(i, 10)), TPP_LINK_OK);
  }
  EXPECT_EQ(tpp_host_pair_queued(&f.pair, 1), 3U);
  EXPECT_EQ(f.Send(f.a, MakeUnit(3, 10)), TPP_LINK_E_WOULD_BLOCK);
  EXPECT_EQ(f.Send(f.b, MakeUnit(9, 10)),
            TPP_LINK_OK);  // the other direction has its own room
  Guarded g(40);
  std::uint32_t len = 0;
  ASSERT_EQ(f.Recv(f.b, g, len), TPP_LINK_OK);
  EXPECT_EQ(g.Copy(len), MakeUnit(0, 10));
  EXPECT_EQ(f.Send(f.a, MakeUnit(3, 10)), TPP_LINK_OK);
  for (std::uint32_t i = 1; i <= 3; i++) {  // the ring wrapped: the order still holds
    ASSERT_EQ(f.Recv(f.b, g, len), TPP_LINK_OK);
    EXPECT_EQ(g.Copy(len), MakeUnit(i, 10));
  }
}

TEST(Pair, RingWrapsManyTimes) {
  const Fixture f(3, 24, kDatagram);
  Guarded g(24);
  for (std::uint32_t i = 0; i < 1000; i++) {
    std::uint32_t len = 0;
    ASSERT_EQ(f.Send(f.a, MakeUnit(i, 4 + i % 20)), TPP_LINK_OK);
    ASSERT_EQ(f.Recv(f.b, g, len), TPP_LINK_OK);
    ASSERT_EQ(g.Copy(len), MakeUnit(i, 4 + i % 20));
  }
  EXPECT_TRUE(g.intact());
}

TEST(Pair, FactsAreTheOnesGivenAndCanChange) {
  Fixture f(2, 50, TPP_LINK_T_BOUNDARIES, 100);
  EXPECT_EQ(f.a.mtu, 50U);
  EXPECT_EQ(f.b.flags, static_cast<std::uint32_t>(TPP_LINK_T_BOUNDARIES));
  EXPECT_EQ(f.a.struct_size, sizeof(tpp_link_transport_ops));
  EXPECT_EQ(f.Send(f.a, MakeUnit(1, 60)), TPP_LINK_E_INVALID_ARGUMENT);  // above the mtu
  EXPECT_EQ(tpp_host_pair_set_facts(&f.pair, 100, kDatagram), TPP_LINK_OK);
  ASSERT_EQ(tpp_host_pair_ops(&f.pair, 0, &f.a), TPP_LINK_OK);
  EXPECT_EQ(f.a.mtu, 100U);
  EXPECT_EQ(f.a.flags, kDatagram);
  EXPECT_EQ(f.Send(f.a, MakeUnit(1, 100)), TPP_LINK_OK);
  EXPECT_EQ(tpp_host_pair_set_facts(&f.pair, 101, kDatagram),
            TPP_LINK_E_INVALID_ARGUMENT);  // above the slot size
}

TEST(Pair, ReceiveBufferTooSmallKeepsTheUnit) {
  const Fixture f(2, 64, kDatagram);
  ASSERT_EQ(f.Send(f.a, MakeUnit(7, 40)), TPP_LINK_OK);
  Guarded small(10), big(64);
  std::uint32_t len = 5;
  EXPECT_EQ(f.Recv(f.b, small, len), TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_EQ(len, 0U);
  EXPECT_TRUE(small.intact());
  ASSERT_EQ(f.Recv(f.b, big, len), TPP_LINK_OK);
  EXPECT_EQ(big.Copy(len), MakeUnit(7, 40));
}

TEST(Pair, StreamModeJoinsAndSplitsChunks) {
  const Fixture f(8, 20, TPP_LINK_T_ORDERED, 64);
  Bytes sent;
  const std::size_t lens[] = {10, 20, 64, 1};
  for (std::uint32_t i = 0; i < 4; i++) {
    Bytes u = MakeUnit(i, lens[i] < 4 ? 4 : lens[i]);
    EXPECT_EQ(f.Send(f.a, u), TPP_LINK_OK);
    sent.insert(sent.end(), u.begin(), u.end());
  }
  EXPECT_EQ(f.Send(f.a, MakeUnit(9, 65)), TPP_LINK_E_INVALID_ARGUMENT);
  Guarded g(7);
  Bytes got;
  for (int i = 0; i < 100; i++) {
    std::uint32_t len = 0;
    ASSERT_EQ(f.Recv(f.b, g, len), TPP_LINK_OK);
    ASSERT_LE(len, 7U);
    if (len == 0) {
      break;
    }
    Bytes chunk = g.Copy(len);
    got.insert(got.end(), chunk.begin(), chunk.end());
  }
  EXPECT_EQ(got, sent);
  EXPECT_TRUE(g.intact());
  EXPECT_EQ(tpp_host_pair_queued(&f.pair, 1), 0U);
}

TEST(Pair, BadArgumentsAndMemory) {
  const Fixture f(2, 32, kDatagram);
  EXPECT_EQ(f.a.send(f.a.user, nullptr, 4), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(f.a.send(f.a.user, MakeUnit(0, 4).data(), 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(f.a.receive(f.a.user, nullptr, 0, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  Bytes mem(10), mem2(1000);
  tpp_host_pair_config c = {};
  c.mtu = 32;
  c.flags = kDatagram;
  c.mem_ab = mem.data();
  c.mem_ab_len = 10;
  c.mem_ba = mem2.data();
  c.mem_ba_len = 1000;
  tpp_host_pair p = {};
  EXPECT_EQ(tpp_host_pair_init(&p, &c), TPP_LINK_E_BUFFER_TOO_SMALL);
  c.mem_ab = mem2.data();
  c.mem_ab_len = 1000;
  c.mtu = 19;
  EXPECT_EQ(tpp_host_pair_init(&p, &c), TPP_LINK_E_INVALID_ARGUMENT);
  c.mtu = 32;
  c.unit_max = 31;
  EXPECT_EQ(tpp_host_pair_init(&p, &c), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_host_pair_init(nullptr, &c), TPP_LINK_E_INVALID_ARGUMENT);
  tpp_link_transport_ops o = {};
  EXPECT_EQ(tpp_host_pair_ops(&p, 2, &o), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
