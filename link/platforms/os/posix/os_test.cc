// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/os/posix/os_test.cc The posix OS port: the clock and the signal of link/platforms/os/os.h, with real threads and real descriptors. @ingroup link_os */
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <thread>

#include "gtest/gtest.h"
#include "link/platforms/os/os.h"
#include "link/platforms/os/posix/posix.h"
#include "tpp/link.h"

namespace {

using std::chrono::milliseconds;

// How many descriptors this process has open (the first 1024 numbers are enough for a test).
int OpenCount() {
  int n = 0;
  for (int fd = 0; fd < 1024; ++fd) {
    n += fcntl(fd, F_GETFD) != -1 ? 1 : 0;
  }
  return n;
}

/// True when fd has bytes to read now.
bool Readable(int fd) {
  pollfd p = {fd, POLLIN, 0};
  return poll(&p, 1, 0) == 1 && (p.revents & POLLIN) != 0;
}

// Makes one signal for a test and ends it.
class Signal {
 public:
  Signal() {
    EXPECT_EQ(tpp_os_signal_init(&s_), TPP_LINK_OK);
  }
  ~Signal() {
    tpp_os_signal_deinit(&s_);
  }
  tpp_os_signal* get() {
    return &s_;
  }

 private:
  tpp_os_signal s_ = {};
};

TEST(OsClock, NeverGoesBackAndFollowsRealTime) {
  const std::uint64_t a = tpp_os_now_ms();
  std::this_thread::sleep_for(milliseconds(30));
  const std::uint64_t b = tpp_os_now_ms();
  EXPECT_GE(b, a + 25);
  EXPECT_LT(b, a + 3000);
  std::uint64_t last = b;
  for (int i = 0; i < 1000; ++i) {
    const std::uint64_t t = tpp_os_now_ms();
    EXPECT_GE(t, last);
    last = t;
  }
}

TEST(OsSignal, WaitReturnsZeroAtTheTime) {
  Signal sig;
  const std::uint64_t start = tpp_os_now_ms();
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), start + 40), 0);
  EXPECT_GE(tpp_os_now_ms(), start + 40);  // never early
  EXPECT_LT(tpp_os_now_ms(), start + 3000);
}

TEST(OsSignal, WaitReturnsOneWhenAnotherThreadWakesIt) {
  Signal sig;
  std::thread waker([&] {
    std::this_thread::sleep_for(milliseconds(30));
    tpp_os_signal_wake(sig.get());
  });
  const std::uint64_t start = tpp_os_now_ms();
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), UINT64_MAX), 1);  // for ever, and it ended
  EXPECT_LT(tpp_os_now_ms(), start + 3000);
  waker.join();
  std::thread isr([&] { tpp_os_signal_wake_from_isr(sig.get()); });
  isr.join();
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), tpp_os_now_ms() + 3000), 1);
}

TEST(OsSignal, AWakeBeforeTheWaitIsKept) {
  Signal sig;
  tpp_os_signal_wake(sig.get());
  const std::uint64_t start = tpp_os_now_ms();
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), start + 5000), 1);
  EXPECT_LT(tpp_os_now_ms(), start + 1000);                           // at once
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), tpp_os_now_ms() + 20), 0);  // and used up
}

TEST(OsSignal, WakesCoalesce) {
  Signal sig;
  for (int i = 0; i < 100000; ++i) {
    tpp_os_signal_wake(sig.get());  // more than a pipe holds: a full pipe is no error
  }
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), tpp_os_now_ms() + 3000), 1);
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), tpp_os_now_ms() + 20), 0);
}

TEST(OsSignal, ATimeAlreadyPastReturnsZeroAtOnceAndKeepsAWake) {
  Signal sig;
  const std::uint64_t start = tpp_os_now_ms();
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), 0), 0);
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), start), 0);
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), start > 5 ? start - 5 : 0), 0);
  tpp_os_signal_wake(sig.get());
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), start), 0);  // the time came: 0, and the wake stays
  EXPECT_EQ(tpp_os_signal_wait(sig.get(), tpp_os_now_ms() + 3000), 1);
  EXPECT_LT(tpp_os_now_ms(), start + 1000);
}

TEST(OsSignal, WhatWasWrittenBeforeTheWakeIsSeenAfterTheWait) {
  Signal sig;
  for (int round = 0; round < 200; ++round) {
    int value = 0;
    std::thread t([&] {
      value = round + 1;
      tpp_os_signal_wake(sig.get());
    });
    EXPECT_EQ(tpp_os_signal_wait(sig.get(), tpp_os_now_ms() + 5000), 1);
    EXPECT_EQ(value, round + 1);
    t.join();
  }
}

TEST(OsSignal, ItsDescriptorIsPollableAndNoneIsLeftAfterDeinit) {
  const int before = OpenCount();
  tpp_os_signal s = {};
  ASSERT_EQ(tpp_os_signal_init(&s), TPP_LINK_OK);
  const int fd = tpp_os_posix_signal_fd(&s);
  ASSERT_GE(fd, 0);
  EXPECT_NE(fcntl(fd, F_GETFD), -1);
  EXPECT_NE(fcntl(fd, F_GETFD) & FD_CLOEXEC, 0);
  EXPECT_NE(fcntl(fd, F_GETFL) & O_NONBLOCK, 0);
  EXPECT_FALSE(Readable(fd));
  tpp_os_signal_wake(&s);
  EXPECT_TRUE(Readable(fd));
  EXPECT_EQ(tpp_os_signal_wait(&s, tpp_os_now_ms() + 1000), 1);
  EXPECT_FALSE(Readable(fd));
  tpp_os_signal_deinit(&s);
  EXPECT_EQ(fcntl(fd, F_GETFD), -1);
  EXPECT_EQ(OpenCount(), before);
  tpp_os_signal_deinit(&s);  // twice, and on a zeroed signal: harmless
  tpp_os_signal_deinit(nullptr);
  EXPECT_EQ(tpp_os_posix_signal_fd(&s), -1);
  EXPECT_EQ(tpp_os_posix_signal_fd(nullptr), -1);
  for (int i = 0; i < 300; ++i) {  // no leak over many lives
    ASSERT_EQ(tpp_os_signal_init(&s), TPP_LINK_OK);
    tpp_os_signal_wake(&s);
    tpp_os_signal_deinit(&s);
  }
  EXPECT_EQ(OpenCount(), before);
}

TEST(OsSignal, BadArgumentsAndAnUnmadeSignal) {
  EXPECT_EQ(tpp_os_signal_init(nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_os_signal_wait(nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  tpp_os_signal zero = {};
  EXPECT_EQ(tpp_os_signal_wait(&zero, UINT64_MAX), TPP_LINK_E_BAD_STATE);  // nothing to wait on, and it does not block
  tpp_os_signal_wake(&zero);                                               // harmless
  tpp_os_signal_wake(nullptr);
  tpp_os_signal_wake_from_isr(nullptr);
  static_assert(sizeof(tpp_os_signal) == TPP_OS_SIGNAL_BYTES);
}

}  // namespace
