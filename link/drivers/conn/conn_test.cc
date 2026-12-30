// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/conn_test.cc The connection of a link to a transport, with a
 * fake transport that owns or borrows a descriptor: begin, bind, finish, step, close and
 * every refusal, in C. Storage and Connection are in storage_test.cc. @ingroup link_conn
 */
#include <fcntl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/conn/conn.h"
#include "link/tests/support/support.h"

namespace {

using tpp_test::Block;

constexpr std::uint32_t kFacts = TPP_LINK_T_BOUNDARIES;

// The source of the driver in these tests: a conn with none refuses its first step
// (nonce_test.cc).
std::uint32_t Fixed(void*) {
  return 0x5EED5EEDU;
}

/// True when fd is an open file descriptor.
bool IsOpen(int fd) {
  return fcntl(fd, F_GETFD) != -1;
}

// A fake transport: it sends nothing, receives nothing, and its state is one descriptor.
std::int32_t FakeSend(void*, const std::uint8_t*, std::uint32_t) {
  return TPP_LINK_OK;
}
/// A transport receive that never has a unit.
std::int32_t FakeReceive(void*, std::uint8_t*, std::uint32_t, std::uint32_t* len) {
  *len = 0;
  return TPP_LINK_OK;
}
/// A transport close that closes the descriptor its state points to.
void FakeClose(void* state) {
  close(*static_cast<int*>(state));
}

// What a driver's open or borrow function does: keep the descriptor in the slot and bind
// the operations.
void Attach(tpp_link_conn& conn, int fd, bool owned) {
  tpp_link_transport_ops ops = {
      sizeof ops, TPP_LINK_ABI_VERSION, &conn.slot, FakeSend, FakeReceive, 244, kFacts};
  std::memcpy(conn.slot.bytes, &fd, sizeof fd);
  ops.user = conn.slot.bytes;
  tpp_link_conn_bind(&conn, &ops, FakeClose, owned ? 1 : 0);
}

/// The config of these tests: no requirement, an MTU of 244.
tpp_link_config Cfg() {
  tpp_link_config c = tpp_test::Config(0);  // no requirement
  c.mtu = 244;
  return c;
}

// A conn full of garbage, as a caller's storage may be.
tpp_link_conn Dirty() {
  tpp_link_conn c;
  std::memset(&c, 0xA5, sizeof c);
  return c;
}

/// True when every byte of c is zero, as a failed factory must leave it.
bool IsZero(const tpp_link_conn& c) {
  const auto* b = reinterpret_cast<const std::uint8_t*>(&c);
  return std::all_of(b, b + sizeof c, [](std::uint8_t x) { return x == 0; });
}

// Connect-like: begin, attach, finish.
std::int32_t Make(tpp_link_conn& conn, Block& mem, int fd, bool owned) {
  const tpp_link_config c = Cfg();
  std::int32_t rc =
      tpp_link_conn_begin(&conn, &c, 244, kFacts, Fixed, nullptr, mem.data(), mem.size());
  if (rc != TPP_LINK_OK) {
    return rc;
  }
  Attach(conn, fd, owned);
  return tpp_link_conn_finish(&conn);
}

TEST(Conn, ConnectThenCloseClosesTheDescriptorAndUseLeavesIt) {
  const tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  for (const bool owned : {true, false}) {
    const int fd = dup(STDIN_FILENO);
    tpp_link_conn conn = Dirty();
    ASSERT_EQ(Make(conn, mem, fd, owned), TPP_LINK_OK);
    EXPECT_EQ(conn.struct_size, sizeof conn);
    EXPECT_NE(tpp_link_conn_link(&conn), nullptr);
    tpp_link_conn_close(&conn);
    EXPECT_EQ(IsOpen(fd), !owned);
    EXPECT_TRUE(IsZero(conn));
    tpp_link_conn_close(&conn);  // twice, and on an empty conn: harmless
    tpp_link_conn_close(nullptr);
    EXPECT_EQ(IsOpen(fd), !owned);
    if (!owned) {
      close(fd);
    }
  }
}

TEST(Conn, TheFirstStepStartsTheHandshakeAndSaysWhenToComeBack) {
  const tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = Dirty();
  const int fd = dup(STDIN_FILENO);
  ASSERT_EQ(Make(conn, mem, fd, true), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_get_state(tpp_link_conn_link(&conn)),
            static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  std::uint64_t next = 0;
  EXPECT_EQ(tpp_link_conn_step(&conn, 1000, &next), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_get_state(tpp_link_conn_link(&conn)),
            static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_GE(next, 1000U);
  EXPECT_EQ(tpp_link_conn_step(&conn, 1001, nullptr), TPP_LINK_OK);
  tpp_link_conn_close(&conn);
  EXPECT_EQ(tpp_link_conn_step(&conn, 1002, &next),
            TPP_LINK_E_INVALID_ARGUMENT);  // empty
}

TEST(Conn, EveryRefusalLeavesTheConnZeroed) {
  tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = Dirty();
  std::uint32_t missing = 77;
  c.transport_flags = TPP_LINK_T_RELIABLE | TPP_LINK_T_ORDERED |
                      TPP_LINK_T_BOUNDARIES;  // asks for two bits the transport lacks
  EXPECT_EQ(tpp_link_conn_begin(&conn, &c, 244, kFacts, Fixed, &missing, mem.data(),
                                mem.size()),
            TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(missing,
            static_cast<std::uint32_t>(TPP_LINK_T_RELIABLE | TPP_LINK_T_ORDERED));
  EXPECT_TRUE(IsZero(conn));
  c = Cfg();
  conn = Dirty();
  c.mtu = 245;  // a unit size the transport cannot carry: no bit is missing
  EXPECT_EQ(tpp_link_conn_begin(&conn, &c, 244, kFacts, Fixed, &missing, mem.data(),
                                mem.size()),
            TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(missing, 0U);
  EXPECT_TRUE(IsZero(conn));
  c = Cfg();
  conn = Dirty();
  EXPECT_EQ(tpp_link_conn_begin(&conn, &c, 244, kFacts, Fixed, nullptr, mem.data(), 100),
            TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_TRUE(IsZero(conn));
  conn = Dirty();
  EXPECT_EQ(tpp_link_conn_begin(&conn, &c, 244, kFacts, Fixed, nullptr, mem.bytes() + 1,
                                mem.size() - 8),
            TPP_LINK_E_INVALID_ARGUMENT);  // not aligned
  EXPECT_TRUE(IsZero(conn));
  conn = Dirty();
  EXPECT_EQ(tpp_link_conn_begin(&conn, nullptr, 244, kFacts, Fixed, nullptr, mem.data(),
                                mem.size()),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_TRUE(IsZero(conn));
  c.max_packet = 0;  // a configuration the core refuses
  conn = Dirty();
  EXPECT_EQ(
      tpp_link_conn_begin(&conn, &c, 244, kFacts, Fixed, nullptr, mem.data(), mem.size()),
      TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_conn_memory_size(&c), 0U);
  EXPECT_EQ(tpp_link_conn_begin(nullptr, &c, 244, kFacts, Fixed, nullptr, mem.data(),
                                mem.size()),
            TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Conn, TheMemorySizeSufficesForAStreamToo) {
  const tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  for (const std::uint32_t facts :
       {kFacts,
        static_cast<std::uint32_t>(TPP_LINK_T_ORDERED)}) {  // a datagram, a byte stream
    ASSERT_EQ(tpp_link_conn_begin(&conn, &c, 244, facts, Fixed, nullptr, mem.data(),
                                  mem.size()),
              TPP_LINK_OK);
    EXPECT_GE(conn.line_cap, 244U);
    tpp_link_conn_close(&conn);
  }
}

TEST(Conn, FramingAndChecksumAreNeverRefused) {
  tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = Dirty();
  c.transport_flags =
      TPP_LINK_T_BOUNDARIES |
      TPP_LINK_T_INTEGRITY;  // Link adds both on a transport that has neither
  std::uint32_t missing = 77;
  ASSERT_EQ(tpp_link_conn_begin(&conn, &c, 244, TPP_LINK_T_ORDERED, Fixed, &missing,
                                mem.data(), mem.size()),
            TPP_LINK_OK);
  EXPECT_EQ(missing, 0U);
  tpp_link_conn_close(&conn);
}

TEST(Conn, ClosingBeforeTheFirstStepOffersNothingAndStepRemembersTheTime) {
  const tpp_link_config c = Cfg();
  Block mem(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = Dirty();
  const int fd = dup(STDIN_FILENO);
  ASSERT_EQ(Make(conn, mem, fd, true), TPP_LINK_OK);
  EXPECT_EQ(conn.last_ms, 0U);
  EXPECT_EQ(tpp_link_conn_step(&conn, 4242, nullptr), TPP_LINK_OK);
  EXPECT_EQ(conn.last_ms, 4242U);
  tpp_link_conn_close(&conn);  // the link is in HELLO: it closes at once, no CLOSE is
                               // queued, and the descriptor goes
  EXPECT_FALSE(IsOpen(fd));
  EXPECT_TRUE(IsZero(conn));
}

}  // namespace
