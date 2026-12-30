// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/defaults_test.cc What the UDP factories do when the application
 * says nothing: the nonce of the first handshake is the operating system's (and a source
 * the application gave is used as it is), and the local address is the wildcard, which
 * the kernel resolves by the route to the peer. @ingroup link_udp */
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "gtest/gtest.h"
#include "board.h"
#include "link/drivers/udp/connect.h"
#include "link/tests/support/host.h"
#include "link/tests/support/support.h"
#include "tpp/link/core/state.h"

namespace {

using tpp_test::Block;

/// The config of these tests: no requirement, an MTU of 244.
tpp_link_config Cfg() {
  tpp_link_config c = tpp_test::Config(0);
  c.mtu = 244;
  return c;
}

// A peer: a socket on an ephemeral port of this machine, and the address text that
// reaches it.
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

/// True when every byte of c is zero, as a failed factory must leave it.
bool IsZero(const tpp_link_conn& c) {
  const auto* b = reinterpret_cast<const std::uint8_t*>(&c);
  return std::all_of(b, b + sizeof c, [](std::uint8_t x) { return x == 0; });
}

// The socket of an open conn.
int Fd(tpp_link_conn& c) {
  return reinterpret_cast<tpp_host_udp*>(c.slot.bytes)->fd;
}

TEST(UdpDefaults, WithoutASourceConnectAndUseStartFromTheHostsNonceEachTime) {
  Peer peer;
  const tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};  // the same conn, memory and clock every time
  for (const bool owned : {true, false}) {
    std::uint32_t seen[2] = {};
    for (std::uint32_t& n : seen) {
      const int fd =
          owned ? -1 : host_test::ConnectedUdpSocket(tpp_host_udp_port(&peer.u));
      ASSERT_EQ(owned ? tpp_link_udp_connect(&conn, peer.address, nullptr, &c, m.data(),
                                             m.size())
                      : tpp_link_udp_use(&conn, fd, nullptr, &c, m.data(), m.size()),
                TPP_LINK_OK);
      EXPECT_EQ(conn.nonce, TPP_BOARD_NONCE);
      ASSERT_EQ(tpp_link_conn_step(&conn, 1000, nullptr), TPP_LINK_OK);
      n = tpp_link_conn_link(&conn)->session.my_nonce;
      tpp_link_conn_close(&conn);
      if (!owned) {
        close(fd);
      }
    }
    EXPECT_NE(seen[0], 0U);
    EXPECT_NE(seen[1], 0U);
    EXPECT_NE(seen[0], seen[1]);
  }
}

TEST(UdpDefaults, ASourceOfTheConfigurationIsUsedAsItIs) {
  Peer peer;
  tpp_link_config c = Cfg();
  c.nonce = [](void*) -> std::uint32_t { return 0x2468ACE1U; };
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  ASSERT_EQ(tpp_link_udp_connect(&conn, peer.address, nullptr, &c, m.data(), m.size()),
            TPP_LINK_OK);
  ASSERT_EQ(tpp_link_conn_step(&conn, 1000, nullptr), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_conn_link(&conn)->session.my_nonce, 0x2468ACE1U);
  EXPECT_EQ(tpp_link_conn_link(&conn)->kept.nonce, c.nonce);
  tpp_link_conn_close(&conn);
}

// The connect names an address of this machine's network interface, not 127.0.0.1, and
// nothing leaves the machine. With the wildcard the kernel picks that interface's address
// as the local one (a dial does the same); bound to 127.0.0.1 the socket keeps the
// loopback address, which is why it could not reach a peer that is not on the loopback.
// No datagram is read: a machine need not deliver to its own interface address.
TEST(UdpDefaults,
     WithoutABindAddressTheSocketIsBoundToTheWildcardAndTheRoutePicksTheLocalAddress) {
  const std::string here = host_test::NonLoopbackAddress();
  if (here.empty()) {
    GTEST_SKIP() << "this machine has no IPv4 address besides the loopback";
  }
  tpp_host_udp peer;
  ASSERT_EQ(tpp_host_udp_open(&peer, "0.0.0.0", 0, 0), TPP_LINK_OK);
  const std::string to = here + ":" + std::to_string(tpp_host_udp_port(&peer));
  const tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  const tpp_link_udp_options explicit_null = {
      TPP_LINK_HEAD(tpp_link_udp_options)};  // bind_ip NULL
  for (const tpp_link_udp_options* options :
       {static_cast<const tpp_link_udp_options*>(nullptr), &explicit_null}) {
    ASSERT_EQ(tpp_link_udp_connect(&conn, to.c_str(), options, &c, m.data(), m.size()),
              TPP_LINK_OK);
    EXPECT_EQ(host_test::LocalAddressOf(Fd(conn)), here);  // not 127.0.0.1
    EXPECT_EQ(tpp_link_conn_step(&conn, 1000, nullptr),
              TPP_LINK_OK);  // the HELLO goes out of the socket
    tpp_link_conn_close(&conn);
  }
  tpp_host_udp_close(&peer);
}

// Spec 4.5: unit 24..1400 bytes. The edges are carried and so is the default; a unit
// below 24 has no room for the CRC trailer, one above 1400 does not fit an Ethernet
// frame. Connect and use alike.
TEST(UdpDefaults, AUnitSizeOf24To1400IsCarriedAndTheNeighboursOfTheEdgesAreUnsupported) {
  Peer peer;
  const tpp_link_config big = Cfg();
  Block m(tpp_link_conn_memory_size(&big));
  tpp_link_conn conn;
  for (const bool owned : {true, false}) {
    for (const std::uint32_t mtu :
         {0U, 1U, 19U, 20U, 23U, 24U, 25U, 244U, 1399U, 1400U, 1401U, 65535U}) {
      tpp_link_config c = Cfg();
      c.mtu =
          mtu == 0
              ? 244
              : (mtu < 244 ? mtu
                           : 244);  // the unit of the link is never above the unit stated
      tpp_link_udp_options o = {TPP_LINK_HEAD(tpp_link_udp_options)};
      o.mtu = mtu;
      const bool carried = mtu == 0 || (mtu >= 24 && mtu <= 1400);
      const int fd =
          owned ? -1 : host_test::ConnectedUdpSocket(tpp_host_udp_port(&peer.u));
      std::memset(&conn, 0xA5, sizeof conn);
      EXPECT_EQ(
          owned ? tpp_link_udp_connect(&conn, peer.address, &o, &c, m.data(), m.size())
                : tpp_link_udp_use(&conn, fd, &o, &c, m.data(), m.size()),
          carried ? TPP_LINK_OK : TPP_LINK_E_UNSUPPORTED)
          << mtu;
      if (carried) {
        EXPECT_EQ(conn.ops.mtu, mtu == 0 ? TPP_HOST_UDP_MTU : mtu);
        tpp_link_conn_close(&conn);
      } else {
        EXPECT_TRUE(IsZero(conn));
      }
      if (!owned) {
        close(fd);
      }
    }
  }
  tpp_link_config c = Cfg();
  c.mtu = 23;  // a link unit that cannot hold a packet and the trailer: the core refuses
               // the configuration
  std::memset(&conn, 0xA5, sizeof conn);
  EXPECT_EQ(tpp_link_udp_connect(&conn, peer.address, nullptr, &c, m.data(), m.size()),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_TRUE(IsZero(conn));
}

}  // namespace
