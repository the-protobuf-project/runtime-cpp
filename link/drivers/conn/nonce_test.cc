// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/nonce_test.cc The nonce of a conn: without a source of the
 * configuration the driver's (here the board's, the operating system's generator on a
 * computer) for the first handshake and for the core's restarts, the source of the
 * configuration as it is, and a conn that has none at all is refused. The HELLO that
 * leaves is read from a fake transport that only records what it is given.
 * @ingroup link_conn */
#include <cstdint>
#include <cstring>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/conn/conn.h"
#include "board.h"
#include "link/tests/support/support.h"
#include "tpp/link/core/state.h"

namespace {

using tpp_test::Block;
using Unit = std::vector<std::uint8_t>;

constexpr std::uint32_t kFacts = TPP_LINK_T_BOUNDARIES;

// The units the conn sent, in order.
std::int32_t Record(void* user, const std::uint8_t* unit, std::uint32_t len) {
  static_cast<std::vector<Unit>*>(user)->emplace_back(unit, unit + len);
  return TPP_LINK_OK;
}
/// A transport receive that never has a unit.
std::int32_t Empty(void*, std::uint8_t*, std::uint32_t, std::uint32_t* len) {
  *len = 0;
  return TPP_LINK_OK;
}

// A source of the application: counts its calls and gives the value it was told.
struct Source {
  std::uint32_t value;
  int calls = 0;
};
/// A nonce source that counts its calls and gives the value the test set.
std::uint32_t Give(void* user) {
  Source* s = static_cast<Source*>(user);
  ++s->calls;
  return s->value;
}

// The configuration of every conn here: no requirement, no source.
tpp_link_config Cfg() {
  tpp_link_config c = tpp_test::Config(0);
  c.mtu = 244;
  return c;
}

// Begins and finishes a conn over a transport that records into sent; config.nonce and
// user as given, fallback as the driver's default.
std::int32_t Make(tpp_link_conn& conn, Block& mem, std::vector<Unit>& sent,
                  std::uint32_t (*fallback)(void*),
                  std::uint32_t (*nonce)(void*) = nullptr, void* user = nullptr) {
  tpp_link_config c = Cfg();
  c.nonce = nonce;
  c.user = user;
  const std::int32_t rc = tpp_link_conn_begin(&conn, &c, 244, kFacts, fallback, nullptr,
                                              mem.data(), mem.size());
  if (rc != TPP_LINK_OK) {
    return rc;
  }
  const tpp_link_transport_ops ops = {
      sizeof ops, TPP_LINK_ABI_VERSION, &sent, Record, Empty, 244, kFacts};
  tpp_link_conn_bind(&conn, &ops, nullptr, 0);
  return tpp_link_conn_finish(&conn);
}

// The nonce of the HELLO at the head of a unit: bytes 2 to 5, little endian (spec.md
// section 3.4).
std::uint32_t HelloNonce(const Unit& u) {
  EXPECT_GE(u.size(), 22U);
  return u.size() < 6
             ? 0U
             : static_cast<std::uint32_t>(u[2]) | static_cast<std::uint32_t>(u[3]) << 8 |
                   static_cast<std::uint32_t>(u[4]) << 16 |
                   static_cast<std::uint32_t>(u[5]) << 24;
}

TEST(ConnNonce, WithoutASourceTheDriversIsTheConnsAndTheCoresForEveryRestart) {
  const tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  std::vector<Unit> sent;
  ASSERT_EQ(Make(conn, mem, sent, TPP_BOARD_NONCE), TPP_LINK_OK);
  EXPECT_EQ(conn.nonce, TPP_BOARD_NONCE);
  EXPECT_EQ(tpp_link_conn_link(&conn)->kept.nonce,
            TPP_BOARD_NONCE);  // the core asks it when a restart needs a nonce
  tpp_link_conn_close(&conn);
}

TEST(ConnNonce, TwoConnsAtTheSameClockInTheSameStorageStartWithDifferentNonZeroNonces) {
  const tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};  // the same conn, the same memory, the same clock
  std::uint32_t seen[3] = {};
  for (std::uint32_t& n : seen) {
    std::vector<Unit> sent;
    ASSERT_EQ(Make(conn, mem, sent, TPP_BOARD_NONCE), TPP_LINK_OK);
    ASSERT_EQ(tpp_link_conn_step(&conn, 1000, nullptr), TPP_LINK_OK);
    ASSERT_FALSE(sent.empty());
    n = HelloNonce(sent[0]);
    EXPECT_EQ(n, tpp_link_conn_link(&conn)->session.my_nonce);
    tpp_link_conn_close(&conn);
  }
  EXPECT_NE(seen[0], 0U);
  EXPECT_NE(seen[1], 0U);
  EXPECT_NE(seen[2], 0U);
  EXPECT_NE(seen[0], seen[1]);
  EXPECT_NE(seen[1], seen[2]);
}

TEST(ConnNonce, ASourceOfTheConfigurationIsUsedAsItIsAndGetsItsUser) {
  Source source{0x13579BDEU};  // even, and not touched
  const tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  std::vector<Unit> sent;
  ASSERT_EQ(Make(conn, mem, sent, TPP_BOARD_NONCE, Give, &source),
            TPP_LINK_OK);  // the driver has a default: it is not used
  EXPECT_EQ(conn.nonce, Give);
  EXPECT_EQ(tpp_link_conn_link(&conn)->kept.nonce, Give);
  EXPECT_EQ(source.calls, 0);
  ASSERT_EQ(tpp_link_conn_step(&conn, 5, nullptr), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_conn_step(&conn, 6, nullptr), TPP_LINK_OK);
  EXPECT_EQ(source.calls, 1);  // once, for the first handshake
  ASSERT_FALSE(sent.empty());
  EXPECT_EQ(HelloNonce(sent[0]), 0x13579BDEU);
  EXPECT_EQ(tpp_link_conn_link(&conn)->session.my_nonce, 0x13579BDEU);
  tpp_link_conn_close(&conn);
}

TEST(ConnNonce, AConnWithNoSourceAtAllIsRefusedAndStartsNothing) {
  const tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  std::vector<Unit> sent;
  ASSERT_EQ(Make(conn, mem, sent, nullptr),
            TPP_LINK_OK);  // neither the configuration nor the driver gave one
  EXPECT_EQ(conn.nonce, nullptr);
  EXPECT_EQ(tpp_link_conn_step(&conn, 1000, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_conn_step(&conn, 1001, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_get_state(tpp_link_conn_link(&conn)),
            static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_TRUE(sent.empty());  // no clock-and-address value was made up
  EXPECT_EQ(conn.started, 0U);
  conn.nonce = TPP_BOARD_NONCE;  // and once it has one, the next step starts
  EXPECT_EQ(tpp_link_conn_step(&conn, 1002, nullptr), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_get_state(tpp_link_conn_link(&conn)),
            static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  tpp_link_conn_close(&conn);
}

TEST(ConnNonce, ASourceWithoutAValueIsIoAndTheNextStepAsksAgain) {
  Source source{0};
  const tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  std::vector<Unit> sent;
  ASSERT_EQ(Make(conn, mem, sent, nullptr, Give, &source), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_conn_step(&conn, 10, nullptr), TPP_LINK_E_IO);
  EXPECT_EQ(tpp_link_get_state(tpp_link_conn_link(&conn)),
            static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  source.value = 77;
  EXPECT_EQ(tpp_link_conn_step(&conn, 11, nullptr), TPP_LINK_OK);
  EXPECT_EQ(source.calls, 2);
  ASSERT_FALSE(sent.empty());
  EXPECT_EQ(HelloNonce(sent[0]), 77U);
  tpp_link_conn_close(&conn);
}

}  // namespace
