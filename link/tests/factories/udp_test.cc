// What udp::Connect does with the defaults of its Options: the wildcard as the local address, so that the route to the peer picks it.
#include <string>

#include "gtest/gtest.h"
#include "link/drivers/udp/udp.hpp"
#include "link/tests/support/host.h"

namespace {

using namespace tpp::link;  // NOLINT: a test file

constexpr Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

// The socket of the connection in s.
int Fd(Storage<kLimits>& s) { return reinterpret_cast<tpp_host_udp*>(s.conn().slot.bytes)->fd; }

// A peer on this machine that is not at 127.0.0.1: with the wildcard the kernel picks the address of the network interface as the local one (a dial does
// the same); a socket bound to 127.0.0.1 keeps the loopback address, which is why it cannot reach a peer that is not on the loopback.
TEST(UdpFactory, ConnectWithoutABindAddressBindsTheWildcardAndTheRoutePicksTheLocalAddress) {
  const std::string here = host_test::NonLoopbackAddress();
  if (here.empty()) GTEST_SKIP() << "this machine has no IPv4 address besides the loopback";
  tpp_host_udp peer;
  ASSERT_EQ(tpp_host_udp_open(&peer, "0.0.0.0", 0, 0), TPP_LINK_OK);
  const std::string to = here + ":" + std::to_string(tpp_host_udp_port(&peer));
  Storage<kLimits> s;
  ASSERT_TRUE(udp::Connect(s, to.c_str(), kConfig));
  EXPECT_EQ(host_test::LocalAddressOf(Fd(s)), here);  // not 127.0.0.1
  s.release();
  ASSERT_TRUE(udp::Connect(s, to.c_str(), kConfig, udp::Options{.bind_address = nullptr}));
  EXPECT_EQ(host_test::LocalAddressOf(Fd(s)), here);
  s.release();
  tpp_host_udp_close(&peer);
}

}  // namespace
