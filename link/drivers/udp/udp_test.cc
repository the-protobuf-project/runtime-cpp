// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/udp_test.cc UDP on 127.0.0.1 with ephemeral ports: units whole,
 * both ways, limits, a foreign sender. @ingroup link_udp */
#include <unistd.h>

#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/support/host.h"
#include "link/drivers/udp/udp.h"

namespace {

using host_test::Bytes;
using host_test::Guarded;
using host_test::MakeUnit;

// Two sockets connected to each other.
struct Duo {
  Duo() {
    EXPECT_EQ(tpp_host_udp_open(&a, nullptr, 0, 0), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_open(&b, "127.0.0.1", 0, 0), TPP_LINK_OK);
    EXPECT_NE(tpp_host_udp_port(&a), 0);
    EXPECT_EQ(tpp_host_udp_connect(&a, "127.0.0.1", tpp_host_udp_port(&b)), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_connect(&b, "127.0.0.1", tpp_host_udp_port(&a)), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_ops(&a, &oa), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_ops(&b, &ob), TPP_LINK_OK);
  }
  ~Duo() {
    tpp_host_udp_close(&a);
    tpp_host_udp_close(&b);
  }
  tpp_host_udp a = {}, b = {};
  tpp_link_transport_ops oa = {}, ob = {};
};

/// Sends unit u through the transport o.
std::int32_t Send(const tpp_link_transport_ops& o, const Bytes& u) {
  return o.send(o.user, u.data(), static_cast<std::uint32_t>(u.size()));
}

// Receive until a unit arrives (at most about two seconds); len 0 when none came.
std::int32_t Wait(const tpp_link_transport_ops& o, Guarded& g, std::uint32_t& len) {
  for (int i = 0; i < 2000; i++) {
    std::int32_t rc =
        o.receive(o.user, g.data(), static_cast<std::uint32_t>(g.size()), &len);
    if (rc != TPP_LINK_OK || len != 0) {
      return rc;
    }
    usleep(1000);
  }
  return TPP_LINK_OK;
}

TEST(Udp, StatesBoundariesOnly) {
  const Duo d;
  EXPECT_EQ(d.oa.mtu, 1400U);
  EXPECT_EQ(d.oa.flags, static_cast<std::uint32_t>(TPP_LINK_T_BOUNDARIES));
  EXPECT_EQ(d.oa.struct_size, sizeof(tpp_link_transport_ops));
  tpp_host_udp u = {};
  EXPECT_EQ(tpp_host_udp_open(&u, nullptr, 0, 1401), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_host_udp_open(&u, nullptr, 0, 19), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_host_udp_open(&u, "not an address", 0, 0), TPP_LINK_E_INVALID_ARGUMENT);
  ASSERT_EQ(tpp_host_udp_open(&u, nullptr, 0, 244), TPP_LINK_OK);
  tpp_link_transport_ops o = {};
  ASSERT_EQ(tpp_host_udp_ops(&u, &o), TPP_LINK_OK);
  EXPECT_EQ(o.mtu, 244U);
  tpp_host_udp_close(&u);
  tpp_host_udp_close(&u);
  EXPECT_EQ(tpp_host_udp_ops(&u, &o), TPP_LINK_E_BAD_STATE);
}

TEST(Udp, UnitsKeepTheirBordersBothWays) {
  const Duo d;
  Guarded g(1400);
  const std::size_t lens[] = {4, 20, 333, 1400, 5};
  for (std::uint32_t i = 0; i < 5; i++) {
    ASSERT_EQ(Send(d.oa, MakeUnit(i, lens[i])), TPP_LINK_OK);
  }
  for (std::uint32_t i = 0; i < 5;
       i++) {  // loopback keeps the order in practice; borders must hold either way
    std::uint32_t len = 0;
    ASSERT_EQ(Wait(d.ob, g, len), TPP_LINK_OK);
    ASSERT_EQ(len, lens[i]);
    EXPECT_EQ(g.Copy(len), MakeUnit(i, lens[i]));
  }
  ASSERT_EQ(Send(d.ob, MakeUnit(77, 100)), TPP_LINK_OK);
  std::uint32_t len = 0;
  ASSERT_EQ(Wait(d.oa, g, len), TPP_LINK_OK);
  EXPECT_EQ(g.Copy(len), MakeUnit(77, 100));
  EXPECT_TRUE(g.intact());
}

TEST(Udp, NothingWaitingIsLengthZero) {
  const Duo d;
  Guarded g(1400);
  std::uint32_t len = 9;
  EXPECT_EQ(d.ob.receive(d.ob.user, g.data(), 1400, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);
}

TEST(Udp, LimitsAndBadArguments) {
  const Duo d;
  EXPECT_EQ(Send(d.oa, MakeUnit(1, 1401)), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(d.oa.send(d.oa.user, MakeUnit(1, 4).data(), 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(d.oa.send(d.oa.user, nullptr, 4), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(d.oa.receive(d.oa.user, nullptr, 0, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  tpp_host_udp lone = {};
  ASSERT_EQ(tpp_host_udp_open(&lone, nullptr, 0, 0), TPP_LINK_OK);
  tpp_link_transport_ops o = {};
  ASSERT_EQ(tpp_host_udp_ops(&lone, &o), TPP_LINK_OK);
  EXPECT_EQ(Send(o, MakeUnit(1, 4)), TPP_LINK_E_BAD_STATE);  // no peer yet
  EXPECT_EQ(tpp_host_udp_connect(&lone, "127.0.0.1", 0), TPP_LINK_E_INVALID_ARGUMENT);
  tpp_host_udp_close(&lone);
}

TEST(Udp, DatagramLongerThanTheBufferIsDroppedNotCut) {
  const Duo d;
  ASSERT_EQ(Send(d.oa, MakeUnit(1, 1000)), TPP_LINK_OK);
  ASSERT_EQ(Send(d.oa, MakeUnit(2, 50)), TPP_LINK_OK);
  Guarded g(100);
  std::uint32_t len = 0;
  ASSERT_EQ(Wait(d.ob, g, len), TPP_LINK_OK);
  EXPECT_EQ(g.Copy(len), MakeUnit(2, 50));
  EXPECT_EQ(d.b.oversize_drops, 1U);
  EXPECT_TRUE(g.intact());
}

TEST(Udp, OnlyThePeerIsHeard) {
  const Duo d;
  tpp_host_udp c = {};
  ASSERT_EQ(tpp_host_udp_open(&c, nullptr, 0, 0), TPP_LINK_OK);
  ASSERT_EQ(tpp_host_udp_connect(&c, "127.0.0.1", tpp_host_udp_port(&d.a)), TPP_LINK_OK);
  tpp_link_transport_ops oc = {};
  ASSERT_EQ(tpp_host_udp_ops(&c, &oc), TPP_LINK_OK);
  ASSERT_EQ(Send(oc, MakeUnit(66, 30)), TPP_LINK_OK);   // a stranger writes to a
  ASSERT_EQ(Send(d.ob, MakeUnit(1, 30)), TPP_LINK_OK);  // the peer writes to a
  Guarded g(1400);
  std::uint32_t len = 0;
  ASSERT_EQ(Wait(d.oa, g, len), TPP_LINK_OK);
  EXPECT_EQ(g.Copy(len), MakeUnit(1, 30));
  usleep(20000);
  ASSERT_EQ(d.oa.receive(d.oa.user, g.data(), 1400, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);  // the stranger's unit never shows
  tpp_host_udp_close(&c);
}

TEST(Udp, SendToAGonePeerIsALostDatagramNotAnError) {
  Duo d;
  tpp_host_udp_close(&d.b);
  for (std::uint32_t i = 0; i < 3; i++) {
    EXPECT_EQ(Send(d.oa, MakeUnit(i, 20)), TPP_LINK_OK);
    usleep(2000);
  }
  Guarded g(1400);
  std::uint32_t len = 0;
  EXPECT_EQ(d.oa.receive(d.oa.user, g.data(), 1400, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);
}

}  // namespace
