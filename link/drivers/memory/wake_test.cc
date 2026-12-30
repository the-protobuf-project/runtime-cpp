// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/wake_test.cc The wait and the wake of the memory driver
 * (api.md section 7.2): with a wake_signal the Connection sleeps on it until its time or
 * a wake, the cases are those every transport passes (conn/wake_cases.h); without one
 * wait and wake stay Unsupported. Also a wake from a signal handler, the host's
 * interrupt. @ingroup link_memory */
#include <chrono>
#include <csignal>
#include <cstdint>
#include <thread>

#include "gtest/gtest.h"
#include "link/drivers/conn/wake_cases.h"
#include "link/drivers/memory/memory.hpp"
#include "link/platforms/os/os.h"
#include "link/tests/support/support.h"

namespace {

using namespace tpp::link;  // NOLINT: a test file
using wake_cases::Took;

constexpr Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};

// A wire, a signal and a Connection over end 0 with that signal as wake_signal (or with
// none).
struct Rig {
  Rig() {
    EXPECT_EQ(tpp_os_signal_init(&signal), TPP_LINK_OK);
  }
  ~Rig() {
    conn.close();
    tpp_os_signal_deinit(&signal);
  }
  void Open(bool with_signal = true) {
    auto made = memory::Connect(storage, wire.a(), kConfig,
                                {.wake_signal = with_signal ? &signal : nullptr});
    ASSERT_TRUE(made);
    conn = made.value();
  }
  tpp_os_signal signal = {};
  memory::Wire<244> wire;
  Storage<kLimits> storage;
  Connection conn;
};

TEST(MemoryWake, AWakeBeforeTheWaitIsKept) {
  Rig r;
  r.Open();
  wake_cases::BeforeTheWait([&](std::uint64_t t) { return r.conn.wait(t).value(); },
                            [&] { return r.conn.wake().value(); });
}

TEST(MemoryWake, AWakeFromAnotherThreadEndsTheWaitThatSleeps) {
  Rig r;
  r.Open();
  wake_cases::DuringTheWait([&](std::uint64_t t) { return r.conn.wait(t).value(); },
                            [&] { return r.conn.wake().value(); });
}

TEST(MemoryWake, OneWakeEndsOneWait) {
  Rig r;
  r.Open();
  wake_cases::OneWakeEndsOneWait([&](std::uint64_t t) { return r.conn.wait(t).value(); },
                                 [&] { return r.conn.wake().value(); });
}

TEST(MemoryWake, NoWakeIsLostBetweenTheLookAndTheWait) {
  Rig r;
  r.Open();
  wake_cases::NoWakeIsLost([&](std::uint64_t t) { return r.conn.wait(t).value(); },
                           [&] { return r.conn.wake().value(); });
}

TEST(MemoryWake, WithoutASignalWaitAndWakeAreUnsupported) {
  Rig r;
  r.Open(false);
  EXPECT_EQ(r.conn.wake().value(), static_cast<std::int32_t>(Status::Unsupported));
  EXPECT_EQ(r.conn.wait(tpp_os_now_ms() + 5000).value(),
            static_cast<std::int32_t>(Status::Unsupported));
}

TEST(MemoryWake, ClosedAndEmptyAreBadState) {
  Rig r;
  r.Open();
  r.conn.close();
  EXPECT_EQ(r.conn.wake(), Status::BadState);
  EXPECT_EQ(r.conn.wait(0), Status::BadState);
  EXPECT_EQ(Connection().wake(), Status::BadState);
}

tpp_link_conn* g_conn = nullptr;

/// The signal handler of the test: wakes the conn, as an interrupt handler would.
extern "C" void OnSignal(int) {
  tpp_link_conn_wake(g_conn);  // the call that an interrupt handler makes: a write to a
                               // pipe, which a signal handler may do
}

TEST(MemoryWake, AWakeFromASignalHandlerEndsTheWaitLikeAnInterrupt) {
  Rig r;
  r.Open();
  g_conn = &r.storage.conn();
  struct sigaction sa = {};
  sa.sa_handler = OnSignal;
  sigemptyset(&sa.sa_mask);
  struct sigaction old = {};
  ASSERT_EQ(sigaction(SIGUSR1, &sa, &old), 0);
  ASSERT_EQ(raise(SIGUSR1), 0);  // before the wait: kept
  {
    const std::uint64_t ms =
        Took([&] { EXPECT_EQ(r.conn.wait(tpp_os_now_ms() + 5000), Status::Ok); });
    EXPECT_LT(ms, 500U);
  }
  std::thread t([] {  // during the wait: a thread raises the signal, so that the handler
                      // runs while the test sleeps in poll
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    raise(SIGUSR1);
  });
  const std::uint64_t took =
      Took([&] { EXPECT_EQ(r.conn.wait(tpp_os_now_ms() + 5000), Status::Ok); });
  t.join();
  EXPECT_GE(took, 60U);
  EXPECT_LT(took, 1500U);
  sigaction(SIGUSR1, &old, nullptr);
  g_conn = nullptr;
}

TEST(MemoryWake, OptionsOfTheOlderSizeAreTakenWithNoSignalAndSmallerOnesAreRefused) {
  Rig r;
  tpp_host_pair_config pc = {};
  std::uint8_t ab[TPP_HOST_QUEUE_MEM(8, 244)] = {}, ba[TPP_HOST_QUEUE_MEM(8, 244)] = {};
  pc.mtu = 244;
  pc.flags = TPP_LINK_T_BOUNDARIES;
  pc.mem_ab = ab;
  pc.mem_ab_len = sizeof ab;
  pc.mem_ba = ba;
  pc.mem_ba_len = sizeof ba;
  tpp_host_pair pair = {};
  ASSERT_EQ(tpp_host_pair_init(&pair, &pc), TPP_LINK_OK);
  tpp_link_config c = tpp_test::Config(0);
  c.mtu = 244;
  tpp_test::Block m(tpp_link_conn_memory_size(&c));
  tpp_link_conn conn = {};
  tpp_link_memory_options o = {TPP_LINK_HEAD(tpp_link_memory_options)};
  o.wake_signal = &r.signal;  // beyond the struct_size of a caller of the release before
                              // wake_signal: read as zero
  o.struct_size = TPP_LINK_MEMORY_OPTIONS_SIZE_1_2;
  ASSERT_EQ(tpp_link_memory_use(&conn, &pair, 0, &o, &c, m.data(), m.size()),
            TPP_LINK_OK);
  EXPECT_EQ(tpp_link_conn_wake(&conn), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(tpp_link_conn_wait(&conn, 1), TPP_LINK_E_UNSUPPORTED);
  tpp_link_conn_close(&conn);
  o.struct_size = TPP_LINK_MEMORY_OPTIONS_SIZE_1_2 - 1;
  EXPECT_EQ(tpp_link_memory_use(&conn, &pair, 0, &o, &c, m.data(), m.size()),
            TPP_LINK_E_ABI_MISMATCH);
  o.struct_size = sizeof o;
  ASSERT_EQ(tpp_link_memory_use(&conn, &pair, 0, &o, &c, m.data(), m.size()),
            TPP_LINK_OK);
  EXPECT_EQ(tpp_link_conn_wake(&conn),
            TPP_LINK_OK);  // the full struct: the signal is used
  tpp_link_conn_close(&conn);
}

}  // namespace
