// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/memory/connect_test.cc The factories of the memory driver: connect owns an end of a wire and closing the conn closes it, use leaves it open and usable; every refusal
 * names its code, reports the missing bits and leaves conn zeroed; and the CLOSE of a closing conn reaches the peer. @ingroup link_memory */
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"
#include "link/drivers/memory/connect.h"
#include "board.h"
#include "link/tests/support/support.h"
#include "tpp/link/core/state.h"

namespace {

using tpp_test::Block;

constexpr std::uint32_t kMtu = 244;

// A wire of two ends with the given facts, and the memory of a link for each end.
struct Wire {
  explicit Wire(std::uint32_t flags = TPP_LINK_T_BOUNDARIES) {
    tpp_host_pair_config c = {};
    c.mtu = kMtu;
    c.flags = flags;
    c.mem_ab = ab;
    c.mem_ab_len = sizeof ab;
    c.mem_ba = ba;
    c.mem_ba_len = sizeof ba;
    EXPECT_EQ(tpp_host_pair_init(&pair, &c), TPP_LINK_OK);
  }
  tpp_host_pair pair = {};
  std::uint8_t ab[TPP_HOST_QUEUE_MEM(8, kMtu)] = {}, ba[TPP_HOST_QUEUE_MEM(8, kMtu)] = {};
};

/// The config of these tests: the memory MTU and the requirement asked for.
tpp_link_config Cfg(std::uint32_t required = 0) {
  tpp_link_config c = tpp_test::Config(required);
  c.mtu = kMtu;
  return c;
}

// What the application learns of the session: the reason of the latest EV_LOST.
void OnEvent(void* user, const tpp_link_event* e) {
  if (e->code == TPP_LINK_EV_LOST) {
    *static_cast<std::int32_t*>(user) = e->arg;
  }
}

/// True when every byte of c is zero, as a failed factory must leave it.
bool IsZero(const tpp_link_conn& c) {
  const auto* b = reinterpret_cast<const std::uint8_t*>(&c);
  return std::all_of(b, b + sizeof c, [](std::uint8_t x) { return x == 0; });
}

// Both ends step until the handshake is over; false if it was not in 200 ms of virtual time.
bool Open(tpp_link_conn& a, tpp_link_conn& b, std::uint64_t& now) {
  for (const std::uint64_t end = now + 200; now < end; now++) {
    tpp_link_conn_step(&a, now, nullptr);
    tpp_link_conn_step(&b, now, nullptr);
    if (tpp_link_get_state(tpp_link_conn_link(&a)) == TPP_LINK_STATE_OPEN && tpp_link_get_state(tpp_link_conn_link(&b)) == TPP_LINK_STATE_OPEN) {
      return true;
    }
  }
  return false;
}

// The nonce of the HELLO that waits at end 1 of the wire (bytes 2 to 5, little endian), 0 when none waits.
std::uint32_t Heard(tpp_host_pair& pair) {
  tpp_link_transport_ops ops;
  std::uint8_t unit[kMtu] = {};
  std::uint32_t len = 0;
  if (tpp_host_pair_ops(&pair, 1, &ops) != TPP_LINK_OK || ops.receive(ops.user, unit, sizeof unit, &len) != TPP_LINK_OK || len < 22) {
    return 0;
  }
  return static_cast<std::uint32_t>(unit[2]) | static_cast<std::uint32_t>(unit[3]) << 8 | static_cast<std::uint32_t>(unit[4]) << 16 |
         static_cast<std::uint32_t>(unit[5]) << 24;
}

// A nonce source that gives 7 the first time, then the value of its end.
struct Source {
  std::uint32_t then;
  int calls = 0;
};
/// A nonce source that gives 7 at its first call, then the nonce the test set.
std::uint32_t Next(void* user) {
  Source* s = static_cast<Source*>(user);
  return ++s->calls == 1 ? 7U : s->then;
}

TEST(MemoryConnect, ConnectOwnsTheEndAndUseLeavesItUsable) {
  Wire w;
  const tpp_link_config c = Cfg();
  Block ma(tpp_link_conn_memory_size(&c)), mb(tpp_link_conn_memory_size(&c));
  tpp_link_conn a = {}, b = {};
  tpp_link_transport_ops ops;
  ASSERT_EQ(tpp_link_memory_connect(&a, &w.pair, 0, nullptr, &c, ma.data(), ma.size()), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_memory_use(&b, &w.pair, 1, nullptr, &c, mb.data(), mb.size()), TPP_LINK_OK);
  EXPECT_EQ(a.struct_size, sizeof a);
  EXPECT_EQ(a.ops.mtu, kMtu);
  EXPECT_EQ(a.ops.flags, static_cast<std::uint32_t>(TPP_LINK_T_BOUNDARIES));
  tpp_link_conn_close(&a);
  tpp_link_conn_close(&b);
  tpp_link_conn_close(&a);  // twice: harmless
  EXPECT_TRUE(IsZero(a));
  EXPECT_TRUE(IsZero(b));
  EXPECT_EQ(tpp_host_pair_ops(&w.pair, 0, &ops), TPP_LINK_E_BAD_STATE);  // connect closed what it took
  ASSERT_EQ(tpp_host_pair_ops(&w.pair, 1, &ops), TPP_LINK_OK);           // use left the end as it was
  const std::uint8_t unit[20] = {1};
  EXPECT_EQ(ops.send(ops.user, unit, sizeof unit), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_memory_use(&b, &w.pair, 1, nullptr, &c, mb.data(), mb.size()), TPP_LINK_OK);  // and a conn can use it again
  tpp_link_conn_close(&b);
  EXPECT_EQ(tpp_link_memory_connect(&a, &w.pair, 0, nullptr, &c, ma.data(), ma.size()), TPP_LINK_E_BAD_STATE);  // a closed end stays closed
  EXPECT_TRUE(IsZero(a));
}

TEST(MemoryConnect, TheCloseOfAClosingConnReachesThePeer) {
  Wire w;
  tpp_link_config c = Cfg();
  std::int32_t lost = 0;
  c.user = &lost;
  c.on_event = OnEvent;
  Block ma(tpp_link_conn_memory_size(&c)), mb(tpp_link_conn_memory_size(&c));
  tpp_link_conn a = {}, b = {};
  ASSERT_EQ(tpp_link_memory_connect(&a, &w.pair, 0, nullptr, &c, ma.data(), ma.size()), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_memory_use(&b, &w.pair, 1, nullptr, &c, mb.data(), mb.size()), TPP_LINK_OK);
  std::uint64_t now = 100;
  ASSERT_TRUE(Open(a, b, now));
  tpp_link_conn_close(&a);  // asks the link to close and offers the CLOSE once; it never waits
  EXPECT_EQ(tpp_host_pair_queued(&w.pair, 1), 1U);
  tpp_link_conn_step(&b, now + 1, nullptr);
  EXPECT_EQ(lost, TPP_LINK_LOST_CLOSE);  // the peer was told, and says why the session ended
  tpp_link_conn_close(&b);
}

TEST(MemoryConnect, WithoutASourceConnectAndUseStartFromTheHostsNonceEachTime) {
  const tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};  // the same conn, memory and clock every time
  for (const bool owned : {true, false}) {
    std::uint32_t seen[2] = {};
    for (std::uint32_t& n : seen) {
      Wire w;
      ASSERT_EQ((owned ? tpp_link_memory_connect : tpp_link_memory_use)(&conn, &w.pair, 0, nullptr, &c, m.data(), m.size()), TPP_LINK_OK);
      EXPECT_EQ(conn.nonce, TPP_BOARD_NONCE);
      ASSERT_EQ(tpp_link_conn_step(&conn, 1000, nullptr), TPP_LINK_OK);
      n = tpp_link_conn_link(&conn)->session.my_nonce;
      EXPECT_EQ(Heard(w.pair), n);  // and that is what the peer is told
      tpp_link_conn_close(&conn);
    }
    EXPECT_NE(seen[0], 0U);
    EXPECT_NE(seen[1], 0U);
    EXPECT_NE(seen[0], seen[1]);
  }
}

TEST(MemoryConnect, ASourceOfTheConfigurationIsUsedAsItIsAndAskedAgainForARestart) {
  Wire w;
  Source sa{100}, sb{200};  // both ends start with 7: the one that hears its own nonce asks its source again
  tpp_link_config ca = Cfg(), cb = Cfg();
  ca.nonce = cb.nonce = Next;
  ca.user = &sa;
  cb.user = &sb;
  Block ma(tpp_link_conn_memory_size(&ca)), mb(tpp_link_conn_memory_size(&cb));
  tpp_link_conn a = {}, b = {};
  ASSERT_EQ(tpp_link_memory_connect(&a, &w.pair, 0, nullptr, &ca, ma.data(), ma.size()), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_memory_use(&b, &w.pair, 1, nullptr, &cb, mb.data(), mb.size()), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_conn_step(&a, 5, nullptr), TPP_LINK_OK);
  EXPECT_EQ(sa.calls, 1);
  EXPECT_EQ(tpp_link_conn_link(&a)->session.my_nonce, 7U);  // as it is
  std::uint64_t now = 6;
  ASSERT_TRUE(Open(a, b, now));
  EXPECT_EQ(sa.calls + sb.calls, 3);  // the restart came from the source of the configuration
  EXPECT_NE(tpp_link_conn_link(&a)->session.my_nonce, tpp_link_conn_link(&b)->session.my_nonce);
  tpp_link_conn_close(&a);
  tpp_link_conn_close(&b);
}

TEST(MemoryConnect, EveryRefusalNamesItsCodeAndLeavesConnZeroed) {
  Wire w;
  tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn;
  std::uint32_t missing = 77;
  tpp_link_memory_options o = {TPP_LINK_HEAD(tpp_link_memory_options), .missing = &missing};
  const auto refuse = [&](std::int32_t want, const tpp_link_config& cfg, std::uint32_t end, std::uint32_t len, tpp_host_pair* p, std::uint32_t miss) {
    std::memset(&conn, 0xA5, sizeof conn);
    EXPECT_EQ(tpp_link_memory_connect(&conn, p, end, &o, &cfg, m.data(), len), want);
    EXPECT_TRUE(IsZero(conn));
    EXPECT_EQ(missing, miss);
    tpp_link_transport_ops ops;
    EXPECT_EQ(tpp_host_pair_ops(&w.pair, end > 1 ? 0 : end, &ops), TPP_LINK_OK);  // the end is as it was
  };
  refuse(TPP_LINK_E_UNSUPPORTED, Cfg(TPP_LINK_T_RELIABLE | TPP_LINK_T_ORDERED | TPP_LINK_T_BOUNDARIES), 0, m.size(), &w.pair,
         TPP_LINK_T_RELIABLE | TPP_LINK_T_ORDERED);
  c.mtu = kMtu + 1;  // a unit size the wire cannot carry: no bit is missing
  refuse(TPP_LINK_E_UNSUPPORTED, c, 0, m.size(), &w.pair, 0);
  refuse(TPP_LINK_E_BUFFER_TOO_SMALL, Cfg(), 0, 100, &w.pair, 0);
  refuse(TPP_LINK_E_INVALID_ARGUMENT, Cfg(), 2, m.size(), &w.pair, 0);
  refuse(TPP_LINK_E_INVALID_ARGUMENT, Cfg(), 0, m.size(), nullptr, 0);
  EXPECT_EQ(tpp_link_memory_connect(nullptr, &w.pair, 0, nullptr, &c, m.data(), m.size()), TPP_LINK_E_INVALID_ARGUMENT);
  o.struct_size = 4;
  refuse(TPP_LINK_E_ABI_MISMATCH, Cfg(), 0, m.size(), &w.pair, 0);
}

}  // namespace
