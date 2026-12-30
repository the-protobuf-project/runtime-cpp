// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/test/poll_test.cc tpp_os_posix_poll: one sleep on a descriptor
 * and on a signal. A wake that came before is met at once and taken out, a descriptor
 * that is ready does not take a wake that is kept, the time ends it, and no signal is no
 * signal. @ingroup link_os */
#include <poll.h>
#include <unistd.h>

#include <chrono>
#include <cstdint>
#include <thread>

#include "gtest/gtest.h"
#include "link/platforms/os/os.h"
#include "link/platforms/os/posix/posix.h"

namespace {

// A pipe that stands for a socket or a tty, and a signal.
struct Rig {
  Rig() {
    EXPECT_EQ(pipe(fds), 0);
    EXPECT_EQ(tpp_os_signal_init(&sig), 0);
  }
  ~Rig() {
    close(fds[0]);
    close(fds[1]);
    tpp_os_signal_deinit(&sig);
  }
  // The milliseconds that a poll takes, and what it returned in *rc.
  std::uint64_t Poll(int timeout_ms, int* rc, tpp_os_signal* s) {
    const std::uint64_t t0 = tpp_os_now_ms();
    *rc = tpp_os_posix_poll(fds[0], s, timeout_ms);
    return tpp_os_now_ms() - t0;
  }
  int fds[2] = {-1, -1};
  tpp_os_signal sig = {};
};

TEST(PosixPoll, AWakeThatCameBeforeEndsItAtOnceAndIsTakenOut) {
  Rig r;
  int rc = -9;
  tpp_os_signal_wake(&r.sig);
  EXPECT_LT(r.Poll(5000, &rc, &r.sig), 500U);
  EXPECT_EQ(rc, 1);
  EXPECT_GE(r.Poll(100, &rc, &r.sig), 90U);  // taken out: the next poll sleeps its time
  EXPECT_EQ(rc, 0);
  EXPECT_EQ(tpp_os_signal_wait(&r.sig, 0), 0);
}

TEST(PosixPoll, ADescriptorThatIsReadyEndsItAndTakesAWakeThatIsReadyToo) {
  Rig r;
  int rc = -9;
  const char b = 'x';
  ASSERT_EQ(write(r.fds[1], &b, 1), 1);
  EXPECT_LT(r.Poll(5000, &rc, &r.sig), 500U);
  EXPECT_EQ(rc, 1);
  tpp_os_signal_wake(&r.sig);
  EXPECT_LT(r.Poll(5000, &rc, &r.sig),
            500U);  // both ready: one poll, and the wake is taken out
  EXPECT_EQ(rc, 1);
  char c = 0;
  ASSERT_EQ(read(r.fds[0], &c, 1), 1);
  tpp_os_signal_wake(&r.sig);
  ASSERT_EQ(write(r.fds[1], &b, 1), 1);
  EXPECT_LT(r.Poll(5000, &rc, &r.sig), 500U);
  ASSERT_EQ(read(r.fds[0], &c, 1), 1);
  EXPECT_EQ(tpp_os_signal_wait(&r.sig, 0), 0);  // taken, as both were ready
}

TEST(PosixPoll, AWakeFromAnotherThreadEndsAPollThatSleeps) {
  Rig r;
  int rc = -9;
  std::thread t([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    tpp_os_signal_wake(&r.sig);
  });
  const std::uint64_t took = r.Poll(-1, &rc, &r.sig);  // for ever, but not for long
  t.join();
  EXPECT_EQ(rc, 1);
  EXPECT_GE(took, 60U);
  EXPECT_LT(took, 1500U);
}

TEST(PosixPoll, TheTimeEndsItAndNoSignalIsNoSignal) {
  Rig r;
  int rc = -9;
  EXPECT_GE(r.Poll(100, &rc, &r.sig), 90U);
  EXPECT_EQ(rc, 0);
  EXPECT_GE(r.Poll(100, &rc, nullptr), 90U);
  EXPECT_EQ(rc, 0);
  tpp_os_signal zeroed = {};
  EXPECT_GE(r.Poll(100, &rc, &zeroed),
            90U);  // a zeroed signal has no descriptor: only fd is polled
  EXPECT_EQ(rc, 0);
  tpp_os_signal_wake(&r.sig);
  EXPECT_LT(r.Poll(0, &rc, nullptr), 500U);  // no signal given: the kept wake is not seen
  EXPECT_EQ(rc, 0);
  EXPECT_LT(r.Poll(0, &rc, &r.sig), 500U);
  EXPECT_EQ(rc, 1);
}

}  // namespace
