// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/wake_test.cc The wake of the UDP driver (api.md section 7.2):
 * tpp_link_conn_wake and Connection::wake end the wait that sleeps in poll on the socket
 * and on the signal of the application, over sockets on 127.0.0.1; the cases are those
 * every transport passes (conn/wake_cases.h). @ingroup link_udp */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/drivers/conn/wake_cases.h"
#include "link/drivers/udp/udp.hpp"
#include "link/platforms/os/os.h"
#include "link/tests/support/support.h"

namespace {

using namespace tpp::link;  // NOLINT: a test file
using wake_cases::Took;

constexpr Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

// A peer socket, a signal and a Connection over UDP with that signal as wake_signal; the
// peer's port is the address of the Connection.
struct Rig {
  Rig() {
    EXPECT_EQ(tpp_os_signal_init(&signal), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_udp_open(&peer, "127.0.0.1", 0, 0), TPP_LINK_OK);
    to = "127.0.0.1:" + std::to_string(tpp_host_udp_port(&peer));
  }
  ~Rig() {
    conn.close();
    tpp_host_udp_close(&peer);
    tpp_os_signal_deinit(&signal);
  }
  // Connects with the signal (or with none).
  void Open(bool with_signal = true) {
    auto made = udp::Connect(storage, to.c_str(), kConfig,
                             {.wake_signal = with_signal ? &signal : nullptr});
    ASSERT_TRUE(made);
    conn = made.value();
  }
  tpp_os_signal signal = {};
  tpp_host_udp peer = {};
  std::string to;
  Storage<kLimits> storage;
  Connection conn;
};

TEST(UdpWake, AWakeBeforeTheWaitIsKept) {
  Rig r;
  r.Open();
  wake_cases::BeforeTheWait([&](std::uint64_t t) { return r.conn.wait(t).value(); },
                            [&] { return r.conn.wake().value(); });
}

TEST(UdpWake, AWakeFromAnotherThreadEndsTheWaitThatSleeps) {
  Rig r;
  r.Open();
  wake_cases::DuringTheWait([&](std::uint64_t t) { return r.conn.wait(t).value(); },
                            [&] { return r.conn.wake().value(); });
}

TEST(UdpWake, OneWakeEndsOneWait) {
  Rig r;
  r.Open();
  wake_cases::OneWakeEndsOneWait([&](std::uint64_t t) { return r.conn.wait(t).value(); },
                                 [&] { return r.conn.wake().value(); });
}

TEST(UdpWake, NoWakeIsLostBetweenTheLookAndTheWait) {
  Rig r;
  r.Open();
  wake_cases::NoWakeIsLost([&](std::uint64_t t) { return r.conn.wait(t).value(); },
                           [&] { return r.conn.wake().value(); });
}

TEST(UdpWake, ThroughTheCFunctionsAndAWakeThatDoesNotHideADatagram) {
  Rig r;
  tpp_link_config c = tpp_test::Config(0);
  c.mtu = 244;
  tpp_test::Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  tpp_link_udp_options o = {TPP_LINK_HEAD(tpp_link_udp_options)};
  o.wake_signal = &r.signal;
  ASSERT_EQ(tpp_link_udp_connect(&conn, r.to.c_str(), &o, &c, m.data(), m.size()),
            TPP_LINK_OK);
  ASSERT_NE(conn.hooks, nullptr);
  EXPECT_NE(conn.hooks->wake, nullptr);
  EXPECT_EQ(tpp_link_conn_wake(&conn), TPP_LINK_OK);
  {
    const std::uint64_t ms = Took([&] {
      EXPECT_EQ(tpp_link_conn_wait(&conn, tpp_os_now_ms() + 5000), TPP_LINK_OK);
    });
    EXPECT_LT(ms, 500U);
  }
  tpp_link_conn_close(&conn);
  EXPECT_EQ(tpp_link_conn_wake(&conn),
            TPP_LINK_E_INVALID_ARGUMENT);  // closed: the conn is empty
}

TEST(UdpWake, WithoutASignalWakeIsUnsupportedAndWaitIsAsBefore) {
  Rig r;
  r.Open(false);
  EXPECT_EQ(r.conn.wake().value(), static_cast<std::int32_t>(Status::Unsupported));
  {
    const std::uint64_t ms =
        Took([&] { EXPECT_EQ(r.conn.wait(tpp_os_now_ms() + 120), Status::Ok); });
    EXPECT_GE(ms, 110U);
  }
  r.conn.close();
  EXPECT_EQ(r.conn.wake(), Status::BadState);
}

TEST(UdpWake, OptionsOfTheOlderSizeAreTakenWithNoSignalAndSmallerOnesAreRefused) {
  Rig r;
  tpp_link_config c = tpp_test::Config(0);
  c.mtu = 244;
  tpp_test::Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  tpp_link_udp_options o = {TPP_LINK_HEAD(tpp_link_udp_options)};
  o.wake_signal = &r.signal;  // beyond the struct_size of a caller of the release before
                              // wake_signal: read as zero
  o.struct_size = TPP_LINK_UDP_OPTIONS_SIZE_1_2;
  ASSERT_EQ(tpp_link_udp_connect(&conn, r.to.c_str(), &o, &c, m.data(), m.size()),
            TPP_LINK_OK);
  EXPECT_EQ(tpp_link_conn_wake(&conn), TPP_LINK_E_UNSUPPORTED);
  {
    const std::uint64_t ms = Took([&] {
      EXPECT_EQ(tpp_link_conn_wait(&conn, tpp_os_now_ms() + 120), TPP_LINK_OK);
    });
    EXPECT_GE(ms, 110U);
  }
  tpp_link_conn_close(&conn);
  o.struct_size = TPP_LINK_UDP_OPTIONS_SIZE_1_2 - 1;
  EXPECT_EQ(tpp_link_udp_connect(&conn, r.to.c_str(), &o, &c, m.data(), m.size()),
            TPP_LINK_E_ABI_MISMATCH);
}

}  // namespace
