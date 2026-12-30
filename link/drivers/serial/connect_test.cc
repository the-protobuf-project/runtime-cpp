// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/serial/connect_test.cc The factories of the serial driver: connect
 * owns the descriptor of the device and closing the conn closes it, use leaves the
 * caller's descriptor open, usable and in the modes the caller gave it; every refusal
 * names its code and the errno and leaks no descriptor. @ingroup link_serial */
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"
#include "link/drivers/serial/connect.h"
#include "board.h"
#include "link/tests/support/host.h"
#include "link/tests/support/support.h"
#include "tpp/link/core/state.h"

namespace {

using host_test::OpenDescriptors;
using tpp_test::Block;

/// True when fd is an open file descriptor.
bool IsOpen(int fd) {
  return fcntl(fd, F_GETFD) != -1;
}

/// The config of these tests: an MTU of 100 and the requirement asked for.
tpp_link_config Cfg(std::uint32_t required = 0) {
  tpp_link_config c = tpp_test::Config(required);
  c.mtu = 100;
  return c;
}

/// True when every byte of c is zero, as a failed factory must leave it.
bool IsZero(const tpp_link_conn& c) {
  const auto* b = reinterpret_cast<const std::uint8_t*>(&c);
  return std::all_of(b, b + sizeof c, [](std::uint8_t x) { return x == 0; });
}

// The descriptor of an open conn.
int Fd(tpp_link_conn& c) {
  return reinterpret_cast<tpp_host_pty*>(c.slot.bytes)->fd;
}

// A pty: the master side, kept open by the driver of this test, and the path of the
// device that a peer opens.
struct Line {
  Line() {
    const tpp_host_pty_config c = {0, tx, sizeof tx};
    EXPECT_EQ(tpp_host_pty_open_master(&master, &c, path, sizeof path), TPP_LINK_OK);
  }
  ~Line() {
    tpp_host_pty_close(&master);
  }
  tpp_host_pty master = {};
  std::uint8_t tx[512] = {};
  char path[128] = {};
};

TEST(SerialConnect, ConnectOwnsTheDeviceAndClosingTheConnClosesIt) {
  Line line;
  const tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  const int before = OpenDescriptors();
  ASSERT_EQ(tpp_link_serial_connect(&conn, line.path, nullptr, &c, m.data(), m.size()),
            TPP_LINK_OK);
  const int fd = Fd(conn);
  EXPECT_TRUE(IsOpen(fd));
  EXPECT_EQ(OpenDescriptors(), before + 1);
  EXPECT_EQ(conn.ops.mtu, TPP_HOST_PTY_DEFAULT_MTU);
  EXPECT_EQ(conn.ops.flags, static_cast<std::uint32_t>(TPP_LINK_T_ORDERED));
  EXPECT_EQ(tpp_link_conn_step(&conn, 1, nullptr), TPP_LINK_OK);
  tpp_link_conn_close(&conn);
  EXPECT_FALSE(IsOpen(fd));
  EXPECT_EQ(OpenDescriptors(), before);
  EXPECT_TRUE(IsZero(conn));
}

TEST(SerialConnect, UseLeavesTheCallersDescriptorOpenAndItsModesAlone) {
  const Line line;
  const tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  termios before = {}, after = {};
  ASSERT_EQ(tcgetattr(line.master.fd, &before), 0);
  ASSERT_EQ(tpp_link_serial_use(&conn, line.master.fd, nullptr, &c, m.data(), m.size()),
            TPP_LINK_OK);
  EXPECT_EQ(Fd(conn), line.master.fd);
  EXPECT_EQ(tpp_link_conn_step(&conn, 1, nullptr), TPP_LINK_OK);
  tpp_link_conn_close(&conn);
  EXPECT_TRUE(IsZero(conn));
  EXPECT_TRUE(IsOpen(line.master.fd));
  ASSERT_EQ(tcgetattr(line.master.fd, &after), 0);
  const auto* was = reinterpret_cast<const std::uint8_t*>(&before);
  EXPECT_TRUE(std::equal(was, was + sizeof before,
                         reinterpret_cast<const std::uint8_t*>(&after)));
  EXPECT_EQ(write(line.master.fd, "x", 1), 1);  // still the caller's, still usable
}

TEST(SerialConnect,
     WithoutASourceConnectAndUseStartFromTheHostsNonceAndAGivenOneIsUsedAsItIs) {
  Line line;
  tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};  // the same conn, memory and clock every time
  for (const bool owned : {true, false}) {
    std::uint32_t seen[2] = {};
    for (std::uint32_t& n : seen) {
      ASSERT_EQ(owned ? tpp_link_serial_connect(&conn, line.path, nullptr, &c, m.data(),
                                                m.size())
                      : tpp_link_serial_use(&conn, line.master.fd, nullptr, &c, m.data(),
                                            m.size()),
                TPP_LINK_OK);
      EXPECT_EQ(conn.nonce, TPP_BOARD_NONCE);
      ASSERT_EQ(tpp_link_conn_step(&conn, 1000, nullptr), TPP_LINK_OK);
      n = tpp_link_conn_link(&conn)->session.my_nonce;
      tpp_link_conn_close(&conn);
    }
    EXPECT_NE(seen[0], 0U);
    EXPECT_NE(seen[1], 0U);
    EXPECT_NE(seen[0], seen[1]);
  }
  c.nonce = [](void*) -> std::uint32_t { return 0x2468ACE0U; };  // a source of the caller
  ASSERT_EQ(tpp_link_serial_use(&conn, line.master.fd, nullptr, &c, m.data(), m.size()),
            TPP_LINK_OK);
  ASSERT_EQ(tpp_link_conn_step(&conn, 1000, nullptr), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_conn_link(&conn)->session.my_nonce, 0x2468ACE0U);
  tpp_link_conn_close(&conn);
}

TEST(SerialConnect, EveryRefusalNamesItsCodeAndLeavesNothingOpen) {
  Line line;
  tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn;
  std::uint32_t missing = 77;
  int os_error = 0;
  tpp_link_serial_options o = {TPP_LINK_HEAD(tpp_link_serial_options),
                               .missing = &missing, .os_error = &os_error};
  const int before = OpenDescriptors();
  const auto refuse = [&](std::int32_t want, const char* path, const tpp_link_config& cfg,
                          std::uint32_t len, std::uint32_t miss) {
    std::memset(&conn, 0xA5, sizeof conn);
    missing = 77;
    EXPECT_EQ(tpp_link_serial_connect(&conn, path, &o, &cfg, m.data(), len), want)
        << (path != nullptr ? path : "null");
    EXPECT_TRUE(IsZero(conn));
    EXPECT_EQ(missing, miss);
    EXPECT_EQ(OpenDescriptors(), before);
  };
  refuse(TPP_LINK_E_INVALID_ARGUMENT, nullptr, c, m.size(), 0);
  refuse(TPP_LINK_E_IO, "/dev/does/not/exist", c, m.size(),
         0);  // the system refuses to open it
  EXPECT_EQ(os_error, ENOENT);
  refuse(TPP_LINK_E_IO, "/dev/null", c, m.size(), 0);  // opens, but is no tty
  EXPECT_NE(os_error, 0);
  refuse(TPP_LINK_E_BUFFER_TOO_SMALL, line.path, c, 100, 0);
  refuse(TPP_LINK_E_UNSUPPORTED, line.path,
         Cfg(TPP_LINK_T_RELIABLE | TPP_LINK_T_ORDERED | TPP_LINK_T_BOUNDARIES), m.size(),
         TPP_LINK_T_RELIABLE);
  c.mtu = TPP_HOST_PTY_DEFAULT_MTU + 1;  // above the unit size stated
  refuse(TPP_LINK_E_UNSUPPORTED, line.path, c, m.size(), 0);
  o.mtu = 19;  // a unit size no link can carry
  refuse(TPP_LINK_E_UNSUPPORTED, line.path, Cfg(), m.size(), 0);
  o.mtu = 65536;
  refuse(TPP_LINK_E_UNSUPPORTED, line.path, Cfg(), m.size(), 0);
  o.mtu = 0;
  o.struct_size = 8;
  refuse(TPP_LINK_E_ABI_MISMATCH, line.path, Cfg(), m.size(), 77);
  EXPECT_EQ(tpp_link_serial_connect(nullptr, line.path, nullptr, &c, m.data(), m.size()),
            TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(SerialConnect, UseRefusesWhatIsNotANonBlockingTty) {
  const Line line;
  const tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn;
  int pipefd[2];
  ASSERT_EQ(pipe(pipefd), 0);
  fcntl(pipefd[0], F_SETFL, fcntl(pipefd[0], F_GETFL, 0) | O_NONBLOCK);
  const int blocking = open("/dev/ptmx", O_RDWR | O_NOCTTY);
  const int before = OpenDescriptors();
  for (const int fd : {-1, 999, pipefd[0], blocking}) {
    std::memset(&conn, 0xA5, sizeof conn);
    EXPECT_EQ(tpp_link_serial_use(&conn, fd, nullptr, &c, m.data(), m.size()),
              TPP_LINK_E_INVALID_ARGUMENT)
        << fd;
    EXPECT_TRUE(IsZero(conn));
  }
  EXPECT_EQ(OpenDescriptors(), before);  // and none was closed
  close(pipefd[0]);
  close(pipefd[1]);
  close(blocking);
}

}  // namespace
