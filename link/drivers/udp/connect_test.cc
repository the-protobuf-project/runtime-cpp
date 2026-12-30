// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/connect_test.cc The factories of the UDP driver: connect owns
 * the socket and closing the conn closes it, use leaves the caller's socket open and
 * usable; every refusal names its code, reports the missing bits and the errno, leaves
 * conn zeroed and leaks no descriptor. @ingroup link_udp */
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "gtest/gtest.h"
#include "link/drivers/udp/connect.h"
#include "link/tests/support/host.h"
#include "link/tests/support/support.h"

namespace {

using host_test::OpenDescriptors;
using tpp_test::Block;

/// True when fd is an open file descriptor.
bool IsOpen(int fd) {
  return fcntl(fd, F_GETFD) != -1;
}

/// The config of these tests: an MTU of 244 and the requirement asked for.
tpp_link_config Cfg(std::uint32_t required = 0) {
  tpp_link_config c = tpp_test::Config(required);
  c.mtu = 244;
  return c;
}

/// True when every byte of c is zero, as a failed factory must leave it.
bool IsZero(const tpp_link_conn& c) {
  const auto* b = reinterpret_cast<const std::uint8_t*>(&c);
  return std::all_of(b, b + sizeof c, [](std::uint8_t x) { return x == 0; });
}

// The socket of an open conn.
int Fd(tpp_link_conn& c) {
  return reinterpret_cast<tpp_host_udp*>(c.slot.bytes)->fd;
}

// A peer: a socket on an ephemeral port, and the address text that reaches it.
struct Peer {
  Peer() {
    EXPECT_EQ(tpp_host_udp_open(&u, nullptr, 0, 0), TPP_LINK_OK);
    std::snprintf(address, sizeof address, "127.0.0.1:%u",
                  static_cast<unsigned>(tpp_host_udp_port(&u)));
  }
  ~Peer() {
    tpp_host_udp_close(&u);
  }
  tpp_host_udp u = {};
  char address[32] = {};
};

TEST(UdpConnect, ConnectOwnsTheSocketAndClosingTheConnClosesIt) {
  Peer peer;
  const tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  const int before = OpenDescriptors();
  ASSERT_EQ(tpp_link_udp_connect(&conn, peer.address, nullptr, &c, m.data(), m.size()),
            TPP_LINK_OK);
  const int fd = Fd(conn);
  EXPECT_TRUE(IsOpen(fd));
  EXPECT_EQ(OpenDescriptors(), before + 1);
  EXPECT_EQ(conn.ops.mtu, TPP_HOST_UDP_MTU);
  EXPECT_EQ(conn.ops.flags, static_cast<std::uint32_t>(TPP_LINK_T_BOUNDARIES));
  EXPECT_EQ(tpp_link_conn_step(&conn, 1, nullptr),
            TPP_LINK_OK);  // the handshake goes out of the socket
  tpp_link_conn_close(&conn);
  EXPECT_FALSE(IsOpen(fd));
  EXPECT_EQ(OpenDescriptors(), before);
  EXPECT_TRUE(IsZero(conn));
}

TEST(UdpConnect, UseLeavesTheCallersSocketOpenAndUsable) {
  const Peer peer;
  const tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  const int fd = socket(AF_INET, SOCK_DGRAM, 0);
  ASSERT_GE(fd, 0);
  ASSERT_EQ(fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK), 0);
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(tpp_host_udp_port(&peer.u));
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  ASSERT_EQ(connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a), 0);
  ASSERT_EQ(tpp_link_udp_use(&conn, fd, nullptr, &c, m.data(), m.size()), TPP_LINK_OK);
  EXPECT_EQ(Fd(conn), fd);
  EXPECT_EQ(tpp_link_conn_step(&conn, 1, nullptr), TPP_LINK_OK);
  tpp_link_conn_close(&conn);
  EXPECT_TRUE(IsZero(conn));
  EXPECT_TRUE(IsOpen(fd));
  EXPECT_EQ(send(fd, "x", 1, 0), 1);  // still the caller's, still usable
  EXPECT_NE(fcntl(fd, F_GETFL, 0) & O_NONBLOCK, 0);
  close(fd);
}

TEST(UdpConnect, EveryRefusalNamesItsCodeAndLeavesNothingOpen) {
  Peer peer;
  tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn;
  std::uint32_t missing = 77;
  int os_error = 0;
  tpp_link_udp_options o = {TPP_LINK_HEAD(tpp_link_udp_options), .missing = &missing,
                            .os_error = &os_error};
  const int before = OpenDescriptors();
  const auto refuse = [&](std::int32_t want, const char* address,
                          const tpp_link_config& cfg, std::uint32_t len,
                          std::uint32_t miss) {
    std::memset(&conn, 0xA5, sizeof conn);
    missing = 77;
    EXPECT_EQ(tpp_link_udp_connect(&conn, address, &o, &cfg, m.data(), len), want)
        << address;
    EXPECT_TRUE(IsZero(conn));
    EXPECT_EQ(missing, miss);
    EXPECT_EQ(OpenDescriptors(), before);
  };
  refuse(TPP_LINK_E_INVALID_ARGUMENT, nullptr, c, m.size(), 0);
  for (const char* bad : {"nonsense", "127.0.0.1", "127.0.0.1:", "127.0.0.1:0",
                          "127.0.0.1:65536", "127.0.0.1:12x", "999.0.0.1:5", ":5"}) {
    refuse(TPP_LINK_E_INVALID_ARGUMENT, bad, c, m.size(), 0);
  }
  refuse(TPP_LINK_E_BUFFER_TOO_SMALL, peer.address, c, 100, 0);
  refuse(TPP_LINK_E_UNSUPPORTED, peer.address,
         Cfg(TPP_LINK_T_RELIABLE | TPP_LINK_T_ORDERED | TPP_LINK_T_BOUNDARIES), m.size(),
         TPP_LINK_T_RELIABLE | TPP_LINK_T_ORDERED);
  c.mtu = TPP_HOST_UDP_MTU + 1;  // a unit size UDP cannot carry
  refuse(TPP_LINK_E_UNSUPPORTED, peer.address, c, m.size(), 0);
  o.mtu = 1401;
  refuse(TPP_LINK_E_UNSUPPORTED, peer.address, Cfg(), m.size(), 0);
  o.mtu = 19;
  refuse(TPP_LINK_E_UNSUPPORTED, peer.address, Cfg(), m.size(), 0);
  o.mtu = 0;
  o.bind_ip = "192.0.2.1";  // an address of no interface of this machine: the system
                            // refuses to bind it
  os_error = 0;
  refuse(TPP_LINK_E_IO, peer.address, Cfg(), m.size(), 0);
  EXPECT_NE(os_error, 0);
  o.bind_ip = "not an address";
  refuse(TPP_LINK_E_INVALID_ARGUMENT, peer.address, Cfg(), m.size(), 0);
  o.bind_ip = nullptr;
  o.bind_port = 70000;
  refuse(TPP_LINK_E_INVALID_ARGUMENT, peer.address, Cfg(), m.size(), 0);
  o.bind_port = 0;
  o.struct_size = 8;
  refuse(TPP_LINK_E_ABI_MISMATCH, peer.address, Cfg(), m.size(), 77);
  EXPECT_EQ(tpp_link_udp_connect(nullptr, peer.address, nullptr, &c, m.data(), m.size()),
            TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(UdpConnect, UseRefusesWhatIsNotAConnectedNonBlockingDatagramSocket) {
  const tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn;
  const int before = OpenDescriptors();
  const int blocking = socket(AF_INET, SOCK_DGRAM, 0);
  const int stream = socket(AF_INET, SOCK_STREAM, 0);
  const int unconnected = socket(AF_INET, SOCK_DGRAM, 0);
  fcntl(unconnected, F_SETFL, fcntl(unconnected, F_GETFL, 0) | O_NONBLOCK);
  fcntl(stream, F_SETFL, fcntl(stream, F_GETFL, 0) | O_NONBLOCK);
  for (const int fd : {-1, 999, blocking, stream, unconnected}) {
    std::memset(&conn, 0xA5, sizeof conn);
    EXPECT_EQ(tpp_link_udp_use(&conn, fd, nullptr, &c, m.data(), m.size()),
              TPP_LINK_E_INVALID_ARGUMENT)
        << fd;
    EXPECT_TRUE(IsZero(conn));
  }
  for (const int fd : {blocking, stream, unconnected}) {
    EXPECT_TRUE(IsOpen(fd));  // none was closed
  }
  close(blocking);
  close(stream);
  close(unconnected);
  EXPECT_EQ(OpenDescriptors(), before);
}

}  // namespace
