// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/wake_cases.h The cases of api.md section 7.2 that every
 * transport must pass, over any wait and wake: a wake before the wait is kept, a wake
 * during the wait ends it, one wake ends one wait, and no wake is lost between "I looked,
 * nothing to do" and "I wait". A test passes two callables: wait(until_ms) and wake(),
 * each answering a TPP_LINK_* code. @ingroup link_conn */
#ifndef TPP_LINK_DRIVERS_CONN_WAKE_CASES_H_
#define TPP_LINK_DRIVERS_CONN_WAKE_CASES_H_

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

#include "gtest/gtest.h"
#include "link/platforms/os/os.h"
#include "tpp/link/codes.h"

namespace wake_cases {

/// How many milliseconds a call takes. @param f the call @return how many milliseconds a
/// call takes
template <typename F> std::uint64_t Took(F&& f) {
  const std::uint64_t t0 = tpp_os_now_ms();
  f();
  return tpp_os_now_ms() - t0;
}

/// A wake with nobody waiting is kept: the wait that comes returns at once, and the one
/// after it sleeps to its time. @param wait the wait of the driver under test @param wake
/// its wake
template <typename Wait, typename Wake> void BeforeTheWait(Wait wait, Wake wake) {
  ASSERT_EQ(wake(), TPP_LINK_OK);
  {
    const std::uint64_t ms =
        Took([&] { EXPECT_EQ(wait(tpp_os_now_ms() + 5000), TPP_LINK_OK); });
    EXPECT_LT(ms, 500U);
  }
  const std::uint64_t took =
      Took([&] { EXPECT_EQ(wait(tpp_os_now_ms() + 150), TPP_LINK_OK); });
  EXPECT_GE(took, 140U);
  EXPECT_LT(took, 1500U);
}

/// A wake from another thread ends a wait that sleeps, a few milliseconds after it.
/// @param wait the wait of the driver under test @param wake its wake
template <typename Wait, typename Wake> void DuringTheWait(Wait wait, Wake wake) {
  std::thread waker([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    EXPECT_EQ(wake(), TPP_LINK_OK);
  });
  const std::uint64_t took =
      Took([&] { EXPECT_EQ(wait(tpp_os_now_ms() + 5000), TPP_LINK_OK); });
  waker.join();
  EXPECT_GE(took, 60U);
  EXPECT_LT(took, 1500U);
}

/// Two wakes with nobody waiting end one wait: the first wait returns at once, the second
/// sleeps to its time. A wake during a wait ends only that wait. @param wait the wait of
/// the driver under test @param wake its wake
template <typename Wait, typename Wake> void OneWakeEndsOneWait(Wait wait, Wake wake) {
  ASSERT_EQ(wake(), TPP_LINK_OK);
  ASSERT_EQ(wake(), TPP_LINK_OK);
  {
    const std::uint64_t ms =
        Took([&] { EXPECT_EQ(wait(tpp_os_now_ms() + 5000), TPP_LINK_OK); });
    EXPECT_LT(ms, 500U);
  }
  {
    const std::uint64_t ms =
        Took([&] { EXPECT_EQ(wait(tpp_os_now_ms() + 150), TPP_LINK_OK); });
    EXPECT_GE(ms, 140U);
  }
  DuringTheWait(wait, wake);
  {
    const std::uint64_t ms =
        Took([&] { EXPECT_EQ(wait(tpp_os_now_ms() + 150), TPP_LINK_OK); });
    EXPECT_GE(ms, 140U);
  }
}

/// A busy loop of n rounds that the compiler keeps, to move a thread by a few hundred
/// nanoseconds. @param n the rounds
inline void Spin(unsigned n) {
  for (volatile unsigned i = 0; i < n; i = i + 1) {}
}

/// The lost-wake race: a waker sets the application's flag and wakes, in a tight loop;
/// the waiter reads the flag and waits (now + 5000). In 100,000 rounds no wait runs its
/// full time, which a wake that fell between the read and the wait would make it do.
/// @param wait the wait of the driver under test @param wake its wake @param rounds the
/// rounds of the race
template <typename Wait, typename Wake>
void NoWakeIsLost(Wait wait, Wake wake, int rounds = 100000) {
  std::atomic<int> ready{0}, flag{0};
  std::atomic<bool> stop{false};  // the waiter gives up after a lost wake: the waker must
                                  // not wait for a round that will not come
  std::thread waker([&] {
    for (int r = 1; r <= rounds; r++) {
      for (unsigned k = 0; ready.load(std::memory_order_acquire) != r; k++) {
        if (stop.load(std::memory_order_relaxed)) {
          return;  // a spin, not a sleep: the waker must land within nanoseconds of the
                   // waiter's look
        }
        if (k > 200000U) {
          std::this_thread::yield();  // (on one core the spin would starve the waiter:
                                      // then it yields)
        }
      }
      Spin(static_cast<unsigned>(r) * 13U %
           300U);  // the waker lands at another point of the waiter's loop each round
      flag.store(r,
                 std::memory_order_release);  // the application's own flag, then the wake
      if (wake() != TPP_LINK_OK) {
        ADD_FAILURE() << "wake failed in round " << r;
      }
    }
  });
  std::uint64_t longest = 0;
  for (int r = 1; r <= rounds; r++) {
    ready.store(r, std::memory_order_release);
    while (flag.load(std::memory_order_acquire) !=
           r) {  // the loop: look at the flag, and only then wait
      Spin(static_cast<unsigned>(r) * 7U %
           400U);  // between the look and the wait, for a time that changes from round to
                   // round
      const std::uint64_t t0 = tpp_os_now_ms();
      if (wait(t0 + 5000) != TPP_LINK_OK) {
        ADD_FAILURE() << "wait failed in round " << r;
      }
      longest = std::max<std::uint64_t>(longest, tpp_os_now_ms() - t0);
      if (longest > 2000U) {
        break;
      }
    }
    if (longest > 2000U) {
      break;
    }
  }
  stop.store(true);
  waker.join();
  EXPECT_LT(longest, 2000U) << "a wait ran (nearly) to its full 5000 ms: a wake was lost";
}

}  // namespace wake_cases

#endif  // TPP_LINK_DRIVERS_CONN_WAKE_CASES_H_
