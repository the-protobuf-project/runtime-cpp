// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/serial/wait_test.cc The wait hook of the serial driver (api.md
 * section 7.1): the application loop "step, then wait until the time step gave back"
 * sleeps in tpp_uart_wait. It returns early when bytes arrive and at the time otherwise,
 * through the driver's function, through the conn, and through C++ Connection::wait.
 * @ingroup link_serial */
#include <chrono>
#include <cstdint>
#include <thread>

#include "gtest/gtest.h"
#include "link/drivers/serial/serial.hpp"
#include "link/platforms/os/os.h"
#include "link/tests/support/host.h"
#include "link/tests/support/support.h"

namespace {

using namespace tpp::link;  // NOLINT: a test file
using std::chrono::milliseconds;

constexpr Limits kLimits{
    .max_packet = 244, .mtu = 244, .max_message = 64, .stream = true};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

// A pty: the master side of the line, with the path of the slave device that the conn
// under test opens.
struct Line {
  Line() {
    const tpp_host_pty_config c = {0, tx, sizeof tx};
    EXPECT_EQ(tpp_host_pty_open_master(&master, &c, path, sizeof path), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_pty_ops(&master, &ops), TPP_LINK_OK);
  }
  ~Line() {
    tpp_host_pty_close(&master);
  }
  // Sends a few bytes from the master after the given milliseconds, from another thread.
  std::thread SendLater(int ms) {
    return std::thread([this, ms] {
      std::this_thread::sleep_for(milliseconds(ms));
      const std::uint8_t b[4] = {1, 2, 3, 4};
      ops.send(ops.user, b, sizeof b);
    });
  }
  tpp_host_pty master = {};
  tpp_link_transport_ops ops = {};
  std::uint8_t tx[512] = {};
  char path[128] = {};
};

// How many milliseconds a call takes.
template <typename F> std::uint64_t Took(F&& f) {
  const std::uint64_t t0 = tpp_os_now_ms();
  f();
  return tpp_os_now_ms() - t0;
}

TEST(SerialWait, ReturnsAtTheTimeWhenNothingComesAndEarlyWhenBytesArrive) {
  Line l;
  tpp_host_pty p = {};
  std::uint8_t tx[128] = {};  // a device end of its own needs a tx buffer of its own
  const tpp_host_pty_config own = {0, tx, sizeof tx};
  ASSERT_EQ(tpp_host_pty_open_device(&p, &own, l.path), TPP_LINK_OK);
  const std::uint64_t until = tpp_os_now_ms() + 150;
  const std::uint64_t took =
      Took([&] { EXPECT_EQ(tpp_host_pty_wait(&p, until), TPP_LINK_OK); });
  EXPECT_GE(tpp_os_now_ms(), until);
  EXPECT_GE(took, 140U);
  EXPECT_LT(took, 1500U);
  std::thread sender = l.SendLater(80);
  {
    const std::uint64_t ms = Took([&] {
      EXPECT_EQ(tpp_host_pty_wait(&p, UINT64_MAX), TPP_LINK_OK);
    });  // for ever, but not for long
    EXPECT_LT(ms, 1500U);
  }
  sender.join();
  {
    const std::uint64_t ms = Took([&] {
      EXPECT_EQ(tpp_host_pty_wait(&p, tpp_os_now_ms() + 5000), TPP_LINK_OK);
    });  // the bytes are still there
    EXPECT_LT(ms, 500U);
  }
  {
    const std::uint64_t ms =
        Took([&] { EXPECT_EQ(tpp_host_pty_wait(&p, 0), TPP_LINK_OK); });
    EXPECT_LT(ms, 500U);
  }
  EXPECT_EQ(tpp_host_pty_wait(nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  tpp_host_pty_close(&p);
  EXPECT_EQ(tpp_host_pty_wait(&p, 0), TPP_LINK_E_BAD_STATE);
}

TEST(SerialWait, TheConnHasTheHookAndTheLoopSleepsInsteadOfSpinning) {
  Line l;
  tpp_link_config c = tpp_test::Config(0);
  c.mtu = 100;
  tpp_test::Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  ASSERT_EQ(tpp_link_serial_connect(&conn, l.path, nullptr, &c, m.data(), m.size()),
            TPP_LINK_OK);
  ASSERT_NE(conn.hooks, nullptr);
  EXPECT_EQ(conn.hooks->events, nullptr);
  {
    const std::uint64_t ms = Took([&] {
      EXPECT_EQ(tpp_link_conn_wait(&conn, tpp_os_now_ms() + 100), TPP_LINK_OK);
    });
    EXPECT_GE(ms, 90U);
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
  std::thread sender = l.SendLater(80);
  {
    const std::uint64_t ms = Took([&] {
      EXPECT_EQ(tpp_link_conn_wait(&conn, tpp_os_now_ms() + 5000), TPP_LINK_OK);
    });
    EXPECT_LT(ms, 1500U);
  }
  sender.join();
  tpp_link_conn_close(&conn);
}

TEST(SerialWait, ConnectionWaitSleepsToTheTimeAndEndsEarlyWhenBytesArrive) {
  Line l;
  Storage<kLimits> s;
  auto made = serial::Connect(s, l.path, kConfig);
  ASSERT_TRUE(made);
  const Connection c = made.value();
  std::uint64_t took =
      Took([&] { EXPECT_EQ(c.wait(tpp_os_now_ms() + 120), Status::Ok); });
  EXPECT_GE(took, 110U);
  EXPECT_LT(took, 1500U);
  std::thread sender = l.SendLater(80);
  took = Took([&] { EXPECT_EQ(c.wait(tpp_os_now_ms() + 5000), Status::Ok); });
  sender.join();
  EXPECT_GE(took, 60U);
  EXPECT_LT(took, 1500U);
  c.close();
  EXPECT_EQ(c.wait(0), Status::BadState);
}

}  // namespace
