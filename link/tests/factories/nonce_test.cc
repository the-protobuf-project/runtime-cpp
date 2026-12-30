// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/factories/nonce_test.cc The nonce of a link made by a C++ factory:
 * without Config::nonce the operating system's, in the first handshake and (through the
 * configuration handed to the core) in every restart; a source the application gave is
 * used as it is. LinkBase::pump makes no nonce up for a link with no source (it starts no
 * handshake), and the factories never leave it a link without one: kept.nonce of the core
 * is set exactly when pump has a source. @ingroup link_tests */
#include <unistd.h>

#include "gtest/gtest.h"
#include "link/tests/factories/rigs.hpp"
#include "link/tests/support/features.h"
#include "link/tests/support/host.h"
#include "tpp/link/core/state.h"

namespace factories {
namespace {

const Config kPlain{.names = {.count = 2, .digest = 0x7E31},
                    .codecs = {Codec::Raw}};  // no nonce source

int g_calls = 0;
// A source of the application: pump uses its value as it is.
std::uint32_t Given() {
  ++g_calls;
  return 0x0BADF00DU;
}

// What the link in s starts its handshake with, after the first pump at a clock value
// that is the same every time.
std::uint32_t FirstNonce(Storage<kLimits> const& s) {
  const tpp_link* l = s.link()->handle();
  EXPECT_NE(l->kept.nonce,
            nullptr);  // pump has a source: a link without one starts nothing
  return l->session.my_nonce;
}

// The same storage, the same clock, a new link each time (and a new rig: a memory wire
// that Connect closed is closed for good).
template <class Rig> void StartsFromTheHostsNonce(bool end_a) {
  Store s;
  std::uint32_t seen[3] = {};
  for (std::uint32_t& n : seen) {
    Rig rig;
    ASSERT_TRUE(rig.ok());
    auto made = end_a ? rig.MakeA(s, kPlain) : rig.MakeB(s, kPlain);
    ASSERT_TRUE(made);
    made.value().pump(1000);
    n = FirstNonce(s);
    s.release();
  }
  for (const std::uint32_t n : seen) {
    EXPECT_NE(n, 0U);
  }
  EXPECT_NE(seen[0], seen[1]);
  EXPECT_NE(seen[1], seen[2]);
}

TEST(FactoriesNonce, UdpConnectStartsFromTheHostsNonce) {
  StartsFromTheHostsNonce<UdpRig>(true);
}
TEST(FactoriesNonce, SerialUseStartsFromTheHostsNonce) {
  TPP_SKIP_WITHOUT_STREAM();
  StartsFromTheHostsNonce<SerialRig>(true);
}
TEST(FactoriesNonce, SerialConnectStartsFromTheHostsNonce) {
  TPP_SKIP_WITHOUT_STREAM();
  StartsFromTheHostsNonce<SerialRig>(false);
}
TEST(FactoriesNonce, MemoryConnectStartsFromTheHostsNonce) {
  StartsFromTheHostsNonce<MemoryRig>(true);
}
TEST(FactoriesNonce, MemoryUseStartsFromTheHostsNonce) {
  StartsFromTheHostsNonce<MemoryRig>(false);
}

TEST(FactoriesNonce, UdpUseStartsFromTheHostsNonce) {
  tpp_host_udp peer;
  ASSERT_EQ(tpp_host_udp_open(&peer, nullptr, 0, 0), TPP_LINK_OK);
  Store s;
  std::uint32_t seen[2] = {};
  for (std::uint32_t& n : seen) {
    const int fd = host_test::ConnectedUdpSocket(tpp_host_udp_port(&peer));
    ASSERT_GE(fd, 0);
    auto made = udp::Use(s, fd, kPlain);
    ASSERT_TRUE(made);
    made.value().pump(1000);
    n = FirstNonce(s);
    s.release();
    close(fd);
  }
  tpp_host_udp_close(&peer);
  EXPECT_NE(seen[0], 0U);
  EXPECT_NE(seen[1], 0U);
  EXPECT_NE(seen[0], seen[1]);
}

// A source in the Config is the source: asked once for the first handshake, and the core
// is handed it for the restarts.
template <class Rig> void UsesTheGivenSource() {
  Rig rig;
  ASSERT_TRUE(rig.ok());
  Config given = kPlain;
  given.nonce = Given;
  Store s;
  g_calls = 0;
  auto made = rig.MakeA(s, given);
  ASSERT_TRUE(made);
  EXPECT_EQ(g_calls, 0);
  made.value().pump(1000);
  made.value().pump(1001);
  EXPECT_EQ(g_calls, 1);
  EXPECT_EQ(FirstNonce(s), 0x0BADF00DU);
}

TEST(FactoriesNonce, UdpUsesTheSourceOfTheConfigAsItIs) {
  UsesTheGivenSource<UdpRig>();
}
TEST(FactoriesNonce, SerialUsesTheSourceOfTheConfigAsItIs) {
  TPP_SKIP_WITHOUT_STREAM();
  UsesTheGivenSource<SerialRig>();
}
TEST(FactoriesNonce, MemoryUsesTheSourceOfTheConfigAsItIs) {
  UsesTheGivenSource<MemoryRig>();
}

}  // namespace
}  // namespace factories
