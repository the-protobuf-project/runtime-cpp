// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/pump_test.cc The pump against fake link entry points (no
 * core): receive order, tick, refused unit kept and sent first. @ingroup link_shared */
#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/memory/pair.h"
#include "link/drivers/shared/pump.h"
#include "link/tests/support/host.h"

namespace {

using host_test::Bytes;
using host_test::MakeUnit;

// What the fake entry points saw and what poll_send will hand out.
struct Fake {
  std::vector<Bytes> received;
  std::vector<std::uint64_t> ticks;
  std::deque<Bytes> outgoing;
  int polls = 0;
  std::int32_t receive_rc = 0;
};
Fake g_fake;  // the entry points are plain C functions: the fake state is a test-local
              // global

}  // namespace

extern "C" {
/// The fake tpp_link_receive: keeps the bytes and answers receive_rc.
std::int32_t tpp_link_receive(tpp_link*, const std::uint8_t* data, std::uint32_t len,
                              std::uint64_t) {
  g_fake.received.emplace_back(data, data + len);
  return g_fake.receive_rc;
}
/// The fake tpp_link_tick: keeps the time.
std::int32_t tpp_link_tick(tpp_link*, std::uint64_t now) {
  g_fake.ticks.push_back(now);
  return TPP_LINK_OK;
}
/// The fake tpp_link_poll_send: gives the next outgoing unit, or nothing.
std::int32_t tpp_link_poll_send(tpp_link*, std::uint8_t* out, std::uint32_t cap,
                                std::uint32_t* out_len, std::uint64_t) {
  g_fake.polls++;
  *out_len = 0;
  if (g_fake.outgoing.empty()) {
    return TPP_LINK_OK;
  }
  const Bytes& u = g_fake.outgoing.front();
  if (u.size() > cap) {
    return TPP_LINK_E_BUFFER_TOO_SMALL;
  }
  std::memcpy(out, u.data(), u.size());
  *out_len = static_cast<std::uint32_t>(u.size());
  g_fake.outgoing.pop_front();
  return TPP_LINK_OK;
}
}

namespace {

constexpr std::uint32_t kFlags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_ORDERED;

/// Two ends of a pair of host queues of slots slots, with the fake link reset.
struct Rig {
  explicit Rig(std::uint32_t slots)
      : ab(static_cast<std::size_t>(TPP_HOST_QUEUE_MEM(slots, 64))),
        ba(ab.size()),
        tx(64),
        rx(64) {
    g_fake = Fake();
    tpp_host_pair_config c = {};
    c.mtu = 64;
    c.flags = kFlags;
    c.mem_ab = ab.data();
    c.mem_ab_len = static_cast<std::uint32_t>(ab.size());
    c.mem_ba = ba.data();
    c.mem_ba_len = static_cast<std::uint32_t>(ba.size());
    EXPECT_EQ(tpp_host_pair_init(&pair, &c), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_pair_ops(&pair, 0, &mine), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_pair_ops(&pair, 1, &theirs), TPP_LINK_OK);
    tpp_host_pump_config pc = {};
    pc.link =
        reinterpret_cast<tpp_link*>(&pair);  // never dereferenced: the fakes ignore it
    pc.ops = &mine;
    pc.tx_buf = tx.data();
    pc.tx_cap = 64;
    pc.rx_buf = rx.data();
    pc.rx_cap = 64;
    EXPECT_EQ(tpp_host_pump_init(&pump, &pc), TPP_LINK_OK);
  }
  Bytes ab, ba, tx, rx;
  tpp_host_pair pair = {};
  tpp_link_transport_ops mine = {}, theirs = {};
  tpp_host_pump pump = {};
};

/// Receives one unit from the transport o; empty when there is none.
Bytes Take(const tpp_link_transport_ops& o) {
  Bytes buf(64);
  std::uint32_t len = 0;
  EXPECT_EQ(o.receive(o.user, buf.data(), 64, &len), TPP_LINK_OK);
  buf.resize(len);
  return buf;
}

TEST(Pump, ReceivesEverythingTicksThenSends) {
  Rig r(8);
  for (std::uint32_t i = 0; i < 3; i++) {
    ASSERT_EQ(r.theirs.send(r.theirs.user, MakeUnit(i, 8).data(), 8), TPP_LINK_OK);
  }
  g_fake.outgoing = {MakeUnit(10, 20), MakeUnit(11, 21)};
  EXPECT_EQ(tpp_host_pump_step(&r.pump, 1234), TPP_LINK_OK);
  ASSERT_EQ(g_fake.received.size(), 3U);
  for (std::uint32_t i = 0; i < 3; i++) {
    EXPECT_EQ(g_fake.received[i], MakeUnit(i, 8));
  }
  ASSERT_EQ(g_fake.ticks.size(), 1U);
  EXPECT_EQ(g_fake.ticks[0], 1234U);
  EXPECT_EQ(Take(r.theirs), MakeUnit(10, 20));
  EXPECT_EQ(Take(r.theirs), MakeUnit(11, 21));
  tpp_host_pump_stats s = {};
  tpp_host_pump_stats_get(&r.pump, &s);
  EXPECT_EQ(s.rx_units, 3U);
  EXPECT_EQ(s.tx_units, 2U);
}

TEST(Pump, KeepsARefusedUnitAndSendsItFirst) {
  Rig r(1);  // one slot: the second unit is refused
  g_fake.outgoing = {MakeUnit(1, 10), MakeUnit(2, 11), MakeUnit(3, 12)};
  EXPECT_EQ(tpp_host_pump_step(&r.pump, 1), TPP_LINK_OK);
  EXPECT_EQ(tpp_host_pump_held(&r.pump), 11U);
  EXPECT_EQ(g_fake.polls, 2);  // the third unit was not asked for while one is kept
  EXPECT_EQ(g_fake.outgoing.size(), 1U);
  EXPECT_EQ(tpp_host_pump_step(&r.pump, 2),
            TPP_LINK_OK);  // still full: nothing new is polled
  EXPECT_EQ(g_fake.polls, 2);
  EXPECT_EQ(Take(r.theirs), MakeUnit(1, 10));
  EXPECT_EQ(tpp_host_pump_step(&r.pump, 3),
            TPP_LINK_OK);  // the kept unit goes before unit 3
  EXPECT_EQ(Take(r.theirs), MakeUnit(2, 11));
  EXPECT_EQ(tpp_host_pump_held(&r.pump), 12U);
  EXPECT_EQ(tpp_host_pump_step(&r.pump, 4), TPP_LINK_OK);
  EXPECT_EQ(Take(r.theirs), MakeUnit(3, 12));
  EXPECT_EQ(tpp_host_pump_held(&r.pump), 0U);
  tpp_host_pump_stats s = {};
  tpp_host_pump_stats_get(&r.pump, &s);
  EXPECT_EQ(s.tx_units, 3U);
  EXPECT_GE(s.tx_blocked, 2U);
  EXPECT_EQ(s.tx_failed, 0U);
}

TEST(Pump, ReportsTheFirstErrorAndStillSends) {
  Rig r(4);
  ASSERT_EQ(r.theirs.send(r.theirs.user, MakeUnit(1, 8).data(), 8), TPP_LINK_OK);
  g_fake.receive_rc = TPP_LINK_E_BAD_STATE;
  g_fake.outgoing = {MakeUnit(5, 9)};
  EXPECT_EQ(tpp_host_pump_step(&r.pump, 5), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(Take(r.theirs), MakeUnit(5, 9));
  EXPECT_EQ(tpp_host_pump_step(nullptr, 5), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Pump, RefusesBadConfiguration) {
  tpp_host_pump p = {};
  const tpp_host_pump_config c = {};
  EXPECT_EQ(tpp_host_pump_init(&p, &c), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_host_pump_init(&p, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
