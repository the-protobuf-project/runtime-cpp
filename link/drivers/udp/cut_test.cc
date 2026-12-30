// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/cut_test.cc No stack is asked to flag a cut datagram: receive
 * reads one byte more than the room it has and drops a datagram that fills that. A
 * datagram of exactly the room is handed on whole; one byte more is dropped and counted,
 * whatever the size of the buffer, and the next datagram is not harmed. @ingroup link_udp
 */
#include <sys/socket.h>
#include <unistd.h>

#include <cstdint>

#include "gtest/gtest.h"
#include "link/drivers/udp/udp.h"
#include "link/tests/support/host.h"

namespace {

using host_test::Bytes;
using host_test::Guarded;
using host_test::MakeUnit;

// Two sockets connected to each other.
struct Duo {
  Duo() {
    EXPECT_EQ(tpp_host_udp_open(&a, nullptr, 0, 0), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_open(&b, "127.0.0.1", 0, 0), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_connect(&a, "127.0.0.1", tpp_host_udp_port(&b)), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_connect(&b, "127.0.0.1", tpp_host_udp_port(&a)), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_ops(&a, &oa), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_ops(&b, &ob), TPP_LINK_OK);
  }
  ~Duo() {
    tpp_host_udp_close(&a);
    tpp_host_udp_close(&b);
  }
  // The bytes of one datagram go out of a, whatever their number (the transport itself
  // refuses more than a unit).
  void Raw(const Bytes& u) {
    EXPECT_EQ(send(a.fd, u.data(), u.size(), 0), static_cast<ssize_t>(u.size()));
  }
  // Receives one datagram into a buffer of cap bytes, asking again for about two seconds
  // until one is handed on or the drops counted so far reach drops; len is 0 when none
  // was handed on.
  std::int32_t Receive(Guarded& g, std::uint32_t cap, std::uint32_t& len,
                       std::uint32_t drops) {
    std::int32_t rc = TPP_LINK_OK;
    for (int i = 0; i < 2000 && rc == TPP_LINK_OK; i++) {
      usleep(1000);
      rc = ob.receive(ob.user, g.data(), cap, &len);
      if (len != 0 || b.oversize_drops + b.empty_drops >= drops) {
        break;
      }
    }
    return rc;
  }
  tpp_host_udp a = {}, b = {};
  tpp_link_transport_ops oa = {}, ob = {};
};

TEST(UdpCut, ADatagramOfExactlyTheRoomIsHandedOnWholeAndOneByteMoreIsDropped) {
  for (const std::uint32_t room : {20U, 100U, 1399U, 1400U}) {
    Duo d;
    Guarded g(room);
    std::uint32_t len = 0;
    d.Raw(MakeUnit(1, room));
    ASSERT_EQ(d.Receive(g, room, len, 99), TPP_LINK_OK);
    ASSERT_EQ(len, room) << room;
    EXPECT_EQ(g.Copy(len), MakeUnit(1, room));
    d.Raw(MakeUnit(2, room + 1));
    d.Raw(MakeUnit(3, 20));
    ASSERT_EQ(
        d.Receive(g, room, len, 99),
        TPP_LINK_OK);  // the long one is skipped, the short one follows in the same call
    ASSERT_EQ(len, 20U) << room;
    EXPECT_EQ(g.Copy(len), MakeUnit(3, 20));
    EXPECT_EQ(d.b.oversize_drops, 1U) << room;
    EXPECT_TRUE(g.intact());
  }
}

TEST(UdpCut, ADatagramAboveTheUnitIsDroppedEvenWhereTheBufferIsLarger) {
  Duo d;
  Guarded g(4000);
  std::uint32_t len = 0;
  d.Raw(MakeUnit(4, TPP_HOST_UDP_MTU + 1));
  ASSERT_EQ(d.Receive(g, 4000, len, 1), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);
  EXPECT_EQ(d.b.oversize_drops, 1U);
  d.Raw(MakeUnit(5, TPP_HOST_UDP_MTU));
  ASSERT_EQ(d.Receive(g, 4000, len, 99), TPP_LINK_OK);
  EXPECT_EQ(len, TPP_HOST_UDP_MTU);
  EXPECT_EQ(g.Copy(len), MakeUnit(5, TPP_HOST_UDP_MTU));
  EXPECT_TRUE(g.intact());
}

TEST(UdpCut, AnEmptyDatagramIsDroppedAndCounted) {
  Duo d;
  Guarded g(100);
  std::uint32_t len = 7;
  d.Raw({});
  d.Raw(MakeUnit(6, 20));
  ASSERT_EQ(d.Receive(g, 100, len, 99), TPP_LINK_OK);
  EXPECT_EQ(len, 20U);
  EXPECT_EQ(d.b.empty_drops, 1U);
}

}  // namespace
