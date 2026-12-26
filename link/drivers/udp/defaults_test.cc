// What the UDP factories do when the application says nothing: the nonce of the first handshake is the operating system's, and a source the
// application gave is used as it is.
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>

#include "gtest/gtest.h"
#include "link/drivers/udp/connect.h"
#include "link/tests/support/host.h"
#include "link/tests/support/support.h"
#include "tpp/link/core/state.h"

namespace {

using tpp_test::Block;

tpp_link_config Cfg() {
  tpp_link_config c = tpp_test::Config(0);
  c.mtu = 244;
  return c;
}

// A peer: a socket on an ephemeral port of this machine, and the address text that reaches it.
struct Peer {
  Peer() {
    EXPECT_EQ(tpp_host_udp_open(&u, nullptr, 0, 0), TPP_LINK_OK);
    std::snprintf(address, sizeof address, "127.0.0.1:%u", static_cast<unsigned>(tpp_host_udp_port(&u)));
  }
  ~Peer() { tpp_host_udp_close(&u); }
  tpp_host_udp u = {};
  char address[32] = {};
};

// A non-blocking datagram socket of the caller's, connected to the peer.
int Socket(const Peer& peer) {
  const int fd = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(tpp_host_udp_port(&peer.u));
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  EXPECT_EQ(fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK), 0);
  EXPECT_EQ(connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a), 0);
  return fd;
}

TEST(UdpDefaults, WithoutASourceConnectAndUseStartFromTheHostsNonceEachTime) {
  Peer peer;
  const tpp_link_config c = Cfg();
  Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};  // the same conn, memory and clock every time
  for (const bool owned : {true, false}) {
    std::uint32_t seen[2] = {};
    for (std::uint32_t& n : seen) {
      const int fd = owned ? -1 : Socket(peer);
      ASSERT_EQ(owned ? tpp_link_udp_connect(&conn, peer.address, nullptr, &c, m.data(), m.size()) : tpp_link_udp_use(&conn, fd, nullptr, &c, m.data(), m.size()),
                TPP_LINK_OK);
      EXPECT_EQ(conn.nonce, tpp_host_nonce);
      ASSERT_EQ(tpp_link_conn_step(&conn, 1000, nullptr), TPP_LINK_OK);
      n = tpp_link_conn_link(&conn)->session.my_nonce;
      tpp_link_conn_close(&conn);
      if (!owned) close(fd);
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
  ASSERT_EQ(tpp_link_udp_connect(&conn, peer.address, nullptr, &c, m.data(), m.size()), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_conn_step(&conn, 1000, nullptr), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_conn_link(&conn)->session.my_nonce, 0x2468ACE1U);
  EXPECT_EQ(tpp_link_conn_link(&conn)->kept.nonce, c.nonce);
  tpp_link_conn_close(&conn);
}

}  // namespace
