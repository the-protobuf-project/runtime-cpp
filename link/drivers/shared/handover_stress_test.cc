// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/handover_stress_test.cc The hand-over queue under stress,
 * for the lock-free and the lock variant alike: eight producer threads put records of
 * changing sizes (put and the two-part put2) into a small queue while one consumer reads,
 * with random pauses; every accepted record must arrive once, whole and in its producer's
 * order. With the lock variant the test double of critical_host.h must also have seen
 * every section end and none nested. @ingroup link_shared */
#include <atomic>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/shared/critical.h"
#include "link/drivers/shared/handover.h"
#include "tpp/link.h"
#if TPP_LINK_LOCKED
#include "link/drivers/shared/critical_host.h"
#endif

namespace {

constexpr std::uint32_t kProducers = 8, kEach = 20000, kMaxBody = 24;

/// The head of a record: who put it, its number, the length of its body and a check of
/// both.
struct Head {
  std::uint32_t producer, number, body_len, check;
};

/// A hash of producer p and record n, for the bytes of the record.
std::uint32_t Mix(std::uint32_t p, std::uint32_t n) {
  return p * 0x9E3779B1U ^ n * 0x85EBCA6BU;
}
/// Byte i of record n of producer p: the reader can check every byte without a copy.
std::uint8_t Byte(std::uint32_t p, std::uint32_t n, std::uint32_t i) {
  return static_cast<std::uint8_t>(Mix(p, n) >> (i % 24)) ^ static_cast<std::uint8_t>(i);
}

/// What each producer got: the records accepted and refused.
struct Result {
  std::uint32_t accepted[kProducers] = {};
  std::uint32_t refused[kProducers] = {};
};

// One producer: record number n has a body of n % (kMaxBody + 1) bytes; odd numbers go in
// with put2 (head and body apart), even ones with put (one buffer). A producer with drop
// = true gives up on a full queue (as an interrupt handler must); the other waits for
// room, so every record arrives.
void Produce(tpp_link_handover* q, std::uint32_t p, bool drop,
             const std::atomic<bool>* go, const std::atomic<bool>* stop, Result* out) {
  while (!go->load()) {
    std::this_thread::yield();
  }
  std::uint32_t rng = 12345U + p;
  for (std::uint32_t n = 0; n < kEach && !stop->load();) {
    const std::uint32_t len = n % (kMaxBody + 1);
    Head h{p, n, len, Mix(p, n)};
    std::uint8_t body[kMaxBody];
    for (std::uint32_t i = 0; i < len; ++i) {
      body[i] = Byte(p, n, i);
    }
    std::int32_t rc = TPP_LINK_OK;
    if ((n & 1U) != 0) {
      rc = tpp_link_handover_put2(q, &h, sizeof h, len == 0 ? nullptr : body, len);
    } else {
      std::uint8_t whole[sizeof h + kMaxBody];
      std::memcpy(whole, &h, sizeof h);
      if (len != 0) {
        std::memcpy(whole + sizeof h, body, len);
      }
      rc = tpp_link_handover_put(q, whole, static_cast<std::uint32_t>(sizeof h + len));
    }
    if (rc == TPP_LINK_OK) {
      ++out->accepted[p];
      ++n;
    } else {
      ASSERT_EQ(rc, TPP_LINK_E_WOULD_BLOCK);
      if (drop) {
        ++out->refused[p];
        ++n;  // the record is dropped; its number is not used again, so the consumer sees
              // a gap, never a repeat
      }
      std::this_thread::yield();
    }
    rng = rng * 1664525U + 1013904223U;
    if ((rng >> 24) < 4) {
      std::this_thread::yield();  // about one pause in sixty
    }
  }
}

/// Producers and a consumer on threads hand records over; each one comes whole and in
/// order (drop: the consumer lets some go).
void RunStress(bool drop) {
  const std::uint32_t slots = 8, record = sizeof(Head) + kMaxBody;
  std::vector<std::uint64_t> mem((tpp_link_handover_memory_size(slots, record) + 7) / 8);
  tpp_link_handover q = {};
  ASSERT_EQ(
      tpp_link_handover_init(&q, mem.data(), static_cast<std::uint32_t>(mem.size() * 8),
                             slots, record),
      TPP_LINK_OK);
#if TPP_LINK_LOCKED
  tpp_link_critical_host_reset();
#endif
  std::atomic<bool> go{false},
      stop{false};  // stop: the consumer failed, the producers leave
  Result result;
  std::vector<std::thread> threads;
  threads.reserve(kProducers);
  for (std::uint32_t p = 0; p < kProducers; ++p) {
    threads.emplace_back(Produce, &q, p, drop, &go, &stop, &result);
  }
  std::int64_t last[kProducers];
  for (std::int64_t& l : last) {
    l = -1;
  }
  std::uint32_t got[kProducers] = {};
  std::atomic<bool> producers_done{false};
  std::thread joiner([&] {
    for (std::thread& t : threads) {
      t.join();
    }
    producers_done = true;
  });
  go = true;
  [&] {
    for (;;) {
      std::uint8_t buf[sizeof(Head) + kMaxBody];
      std::uint32_t len = 0;
      const bool finished =
          producers_done.load();  // read before the get: a record put before the
                                  // producers ended is in the queue by then
      ASSERT_EQ(tpp_link_handover_get(&q, buf, sizeof buf, &len), TPP_LINK_OK);
      if (len == 0) {
        if (finished) {
          break;
        }
        std::this_thread::yield();
        continue;
      }
      ASSERT_GE(len, sizeof(Head));
      Head h;
      std::memcpy(&h, buf, sizeof h);
      ASSERT_LT(h.producer, kProducers);
      ASSERT_EQ(len, sizeof h + h.body_len);
      ASSERT_EQ(h.check, Mix(h.producer, h.number));
      ASSERT_GT(static_cast<std::int64_t>(h.number),
                last[h.producer]);  // in the producer's order, and never twice
      last[h.producer] = h.number;
      for (std::uint32_t i = 0; i < h.body_len; ++i) {
        ASSERT_EQ(buf[sizeof h + i], Byte(h.producer, h.number, i));
      }
      ++got[h.producer];
    }
  }();
  stop = true;  // after a failed ASSERT the consumer is gone: let the producers go
  joiner.join();
  for (std::uint32_t p = 0; p < kProducers; ++p) {
    EXPECT_EQ(got[p], result.accepted[p])
        << "producer " << p;  // what was accepted arrived: nothing lost
    EXPECT_EQ(result.accepted[p] + result.refused[p], kEach) << "producer " << p;
    if (!drop) {
      EXPECT_EQ(got[p], kEach) << "producer " << p;
    }
  }
#if TPP_LINK_LOCKED
  tpp_link_critical_stats s = {};
  tpp_link_critical_host_stats(&s);
  EXPECT_GT(s.enters, 0U);
  EXPECT_EQ(s.enters, s.leaves);
  EXPECT_EQ(s.violations, 0U);
  EXPECT_EQ(s.max_depth, 1U);
#endif
}

TEST(HandoverStress, EightProducersThatWaitLoseNothing) {
  RunStress(false);
}

TEST(HandoverStress, EightProducersThatDropOnFullKeepWhatWasAccepted) {
  RunStress(true);
}

}  // namespace
