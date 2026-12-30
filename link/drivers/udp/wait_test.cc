// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/wait_test.cc The wait hook of the UDP driver (api.md
 * section 7.1): the application loop "step, then wait until the time step gave back"
 * sleeps in poll on the socket. It returns early when a datagram arrives and at the time
 * otherwise, and does so through the C function, through the conn, and through C++
 * Connection::wait. @ingroup link_udp */
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>

#include "gtest/gtest.h"
#include "link/drivers/udp/udp.hpp"
#include "link/platforms/os/os.h"
#include "link/tests/support/host.h"
#include "link/tests/support/support.h"

namespace {

using namespace tpp::link;  // NOLINT: a test file
using host_test::MakeUnit;
using std::chrono::milliseconds;

constexpr Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

// Two sockets connected to each other.
struct Duo {
  Duo() {
    EXPECT_EQ(tpp_host_udp_open(&a, nullptr, 0, 0), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_open(&b, "127.0.0.1", 0, 0), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_connect(&a, "127.0.0.1", tpp_host_udp_port(&b)), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_connect(&b, "127.0.0.1", tpp_host_udp_port(&a)), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_ops(&a, &oa), TPP_LINK_OK);
  }
  ~Duo() {
    tpp_host_udp_close(&a);
    tpp_host_udp_close(&b);
  }
  // Points a at another port of this machine (UDP may be connected again).
  void Aim(std::uint16_t port) {
    EXPECT_EQ(tpp_host_udp_connect(&a, "127.0.0.1", port), TPP_LINK_OK);
  }
  // Sends one datagram from a after the given milliseconds, from another thread.
  std::thread SendLater(int ms) {
    return std::thread([this, ms] {
      std::this_thread::sleep_for(milliseconds(ms));
      const auto u = MakeUnit(1, 30);
      oa.send(oa.user, u.data(), static_cast<std::uint32_t>(u.size()));
    });
  }
  tpp_host_udp a = {}, b = {};
  tpp_link_transport_ops oa = {};
};

// How many milliseconds a call takes.
template <typename F> std::uint64_t Took(F&& f) {
  const std::uint64_t t0 = tpp_os_now_ms();
  f();
  return tpp_os_now_ms() - t0;
}

TEST(UdpWait, ReturnsAtTheTimeWhenNothingComes) {
  Duo d;
  const std::uint64_t until = tpp_os_now_ms() + 150;
  const std::uint64_t took =
      Took([&] { EXPECT_EQ(tpp_host_udp_wait(&d.b, until), TPP_LINK_OK); });
  EXPECT_GE(tpp_os_now_ms(), until);
  EXPECT_GE(took, 140U);
  EXPECT_LT(took, 1500U);
}

TEST(UdpWait, ReturnsEarlyWhenADatagramArrives) {
  Duo d;
  std::thread sender = d.SendLater(80);
  const std::uint64_t took = Took([&] {
    EXPECT_EQ(tpp_host_udp_wait(&d.b, UINT64_MAX), TPP_LINK_OK);
  });  // for ever, but not for long
  sender.join();
  EXPECT_GE(took, 60U);
  EXPECT_LT(took, 1500U);
  {
    const std::uint64_t ms = Took([&] {
      EXPECT_EQ(tpp_host_udp_wait(&d.b, tpp_os_now_ms() + 5000), TPP_LINK_OK);
    });  // the datagram is still there
    EXPECT_LT(ms, 500U);
  }
}

TEST(UdpWait, ATimeThatHasPassedAndBadArgumentsReturnAtOnce) {
  Duo d;
  {
    const std::uint64_t ms =
        Took([&] { EXPECT_EQ(tpp_host_udp_wait(&d.b, 0), TPP_LINK_OK); });
    EXPECT_LT(ms, 500U);
  }
  {
    const std::uint64_t ms =
        Took([&] { EXPECT_EQ(tpp_host_udp_wait(&d.b, tpp_os_now_ms()), TPP_LINK_OK); });
    EXPECT_LT(ms, 500U);
  }
  EXPECT_EQ(tpp_host_udp_wait(nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  tpp_host_udp_close(&d.b);
  EXPECT_EQ(tpp_host_udp_wait(&d.b, tpp_os_now_ms() + 5000), TPP_LINK_E_BAD_STATE);
}

TEST(UdpWait, TheConnHasTheHookAndTheLoopSleepsInsteadOfSpinning) {
  const Duo d;
  const std::string to = "127.0.0.1:" + std::to_string(tpp_host_udp_port(&d.a));
  tpp_link_config c = tpp_test::Config(0);
  c.mtu = 244;
  tpp_test::Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  EXPECT_EQ(tpp_link_conn_wait(&conn, 1), TPP_LINK_E_INVALID_ARGUMENT);
  ASSERT_EQ(tpp_link_udp_connect(&conn, to.c_str(), nullptr, &c, m.data(), m.size()),
            TPP_LINK_OK);
  ASSERT_NE(conn.hooks, nullptr);
  EXPECT_EQ(conn.hooks->events, nullptr);
  {
    const std::uint64_t ms = Took([&] {
      EXPECT_EQ(tpp_link_conn_wait(&conn, tpp_os_now_ms() + 100), TPP_LINK_OK);
    });
    EXPECT_LT(ms, 1500U);
  }
  int steps = 0;
  const std::uint64_t end = tpp_os_now_ms() + 600;
  while (tpp_os_now_ms() <
         end) {  // the application loop: step, then wait until the time step asks for
    std::uint64_t next = 0;
    ASSERT_EQ(tpp_link_conn_step(&conn, tpp_os_now_ms(), &next), TPP_LINK_OK);
    ASSERT_EQ(tpp_link_conn_wait(&conn, next < end ? next : end), TPP_LINK_OK);
    steps++;
  }
  EXPECT_GE(steps, 1);
  EXPECT_LT(steps, 60) << "a loop that spins would step thousands of times";
  tpp_link_conn_close(&conn);
}

TEST(UdpWait, TheConnWaitEndsEarlyWhenADatagramFromThePeerArrives) {
  Duo d;
  const std::string to = "127.0.0.1:" + std::to_string(tpp_host_udp_port(&d.a));
  tpp_link_config c = tpp_test::Config(0);
  c.mtu = 244;
  tpp_test::Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  ASSERT_EQ(tpp_link_udp_connect(&conn, to.c_str(), nullptr, &c, m.data(), m.size()),
            TPP_LINK_OK);
  d.Aim(tpp_host_udp_port(reinterpret_cast<tpp_host_udp*>(conn.slot.bytes)));
  std::thread sender = d.SendLater(80);
  const std::uint64_t took = Took(
      [&] { EXPECT_EQ(tpp_link_conn_wait(&conn, tpp_os_now_ms() + 5000), TPP_LINK_OK); });
  sender.join();
  EXPECT_GE(took, 60U);
  EXPECT_LT(took, 1500U);
  tpp_link_conn_close(&conn);
}

TEST(UdpWait, ConnectionWaitSleepsToTheTimeAndEndsEarlyWhenADatagramArrives) {
  Duo d;
  const std::string to = "127.0.0.1:" + std::to_string(tpp_host_udp_port(&d.a));
  Storage<kLimits> s;
  auto made = udp::Connect(s, to.c_str(), kConfig);
  ASSERT_TRUE(made);
  const Connection c = made.value();
  std::uint64_t took =
      Took([&] { EXPECT_EQ(c.wait(tpp_os_now_ms() + 120), Status::Ok); });
  EXPECT_GE(took, 110U);
  EXPECT_LT(took, 1500U);
  d.Aim(tpp_host_udp_port(reinterpret_cast<tpp_host_udp*>(s.conn().slot.bytes)));
  std::thread sender = d.SendLater(80);
  took = Took([&] { EXPECT_EQ(c.wait(tpp_os_now_ms() + 5000), Status::Ok); });
  sender.join();
  EXPECT_GE(took, 60U);
  EXPECT_LT(took, 1500U);
  c.close();
  EXPECT_EQ(c.wait(0), Status::BadState);
}

}  // namespace
