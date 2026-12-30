// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/shared/handover_test.cc The hand-over queue: order, full, bad arguments, and four producer threads against one consumer. @ingroup link_shared */
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <deque>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/shared/handover.h"
#include "tpp/link.h"

namespace {

// A queue with its memory (aligned to 8, as init asks).
class Queue {
 public:
  Queue(std::uint32_t slots, std::uint32_t record_bytes) : mem_((tpp_link_handover_memory_size(slots, record_bytes) + 7) / 8) {
    EXPECT_EQ(tpp_link_handover_init(&q_, mem_.data(), static_cast<std::uint32_t>(mem_.size() * 8), slots, record_bytes), TPP_LINK_OK);
  }
  tpp_link_handover* get() {
    return &q_;
  }
  std::int32_t Put(std::uint32_t v) {
    return tpp_link_handover_put(&q_, &v, sizeof v);
  }
  // The next record as a number, or -1 when there is none.
  std::int64_t Take() {
    std::uint32_t v = 0, len = 99;
    EXPECT_EQ(tpp_link_handover_get(&q_, &v, sizeof v, &len), TPP_LINK_OK);
    if (len == 0) {
      return -1;
    }
    EXPECT_EQ(len, sizeof v);
    return v;
  }

 private:
  std::vector<std::uint64_t> mem_;
  tpp_link_handover q_ = {};
};

TEST(Handover, MemorySizeIsZeroForBadArguments) {
  for (const std::uint32_t slots : {0U, 1U, 3U, 6U, 100U, 1023U, 1025U, 2048U}) {
    EXPECT_EQ(tpp_link_handover_memory_size(slots, 8), 0U) << slots;
  }
  EXPECT_EQ(tpp_link_handover_memory_size(4, 0), 0U);
  EXPECT_EQ(tpp_link_handover_memory_size(4, 65536), 0U);
  EXPECT_NE(tpp_link_handover_memory_size(2, 1), 0U);
  EXPECT_NE(tpp_link_handover_memory_size(1024, 65535), 0U);
  EXPECT_EQ(tpp_link_handover_memory_size(8, 8) % 8, 0U);
  EXPECT_GE(tpp_link_handover_memory_size(8, 8), 8U * 8U);
  EXPECT_GT(tpp_link_handover_memory_size(16, 8), tpp_link_handover_memory_size(8, 8));
  EXPECT_GT(tpp_link_handover_memory_size(8, 64), tpp_link_handover_memory_size(8, 8));
}

TEST(Handover, InitRefusesBadArguments) {
  std::vector<std::uint64_t> mem(1024);
  tpp_link_handover q = {};
  const std::uint32_t need = tpp_link_handover_memory_size(8, 16);
  ASSERT_LE(need, mem.size() * 8);
  EXPECT_EQ(tpp_link_handover_init(nullptr, mem.data(), need, 8, 16), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_init(&q, nullptr, need, 8, 16), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_init(&q, reinterpret_cast<char*>(mem.data()) + 4, need, 8, 16), TPP_LINK_E_INVALID_ARGUMENT);  // not aligned
  EXPECT_EQ(tpp_link_handover_init(&q, mem.data(), need, 7, 16), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_init(&q, mem.data(), need, 8, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_init(&q, mem.data(), need - 1, 8, 16), TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_EQ(tpp_link_handover_init(&q, mem.data(), need, 8, 16), TPP_LINK_OK);
}

TEST(Handover, PutAndGetRefuseBadArguments) {
  Queue queue(4, 8);
  std::uint8_t rec[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9};
  std::uint32_t len = 5;
  EXPECT_EQ(tpp_link_handover_put(nullptr, rec, 4), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_put(queue.get(), nullptr, 4), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_put(queue.get(), rec, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_put(queue.get(), rec, 9), TPP_LINK_E_INVALID_ARGUMENT);  // longer than a record
  EXPECT_EQ(tpp_link_handover_get(nullptr, rec, 8, &len), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_get(queue.get(), nullptr, 8, &len), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_get(queue.get(), rec, 8, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_get(queue.get(), rec, 8, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);                                                  // empty: len is set to 0
  EXPECT_EQ(tpp_link_handover_put(queue.get(), rec, 8), TPP_LINK_OK);  // the largest record
  len = 0;
  EXPECT_EQ(tpp_link_handover_get(queue.get(), rec, 4, &len), TPP_LINK_E_BUFFER_TOO_SMALL);  // it stays queued
  EXPECT_EQ(len, 8U);
  EXPECT_EQ(tpp_link_handover_get(queue.get(), rec, 8, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 8U);
  tpp_link_handover zero = {};  // never made
  EXPECT_EQ(tpp_link_handover_put(&zero, rec, 4), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_handover_get(&zero, rec, 8, &len), TPP_LINK_E_BAD_STATE);
}

TEST(Handover, RecordsKeepTheirBytesAndLengths) {
  Queue queue(4, 13);
  for (std::uint32_t n = 1; n <= 13; ++n) {
    std::uint8_t in[13], out[13] = {};
    for (std::uint32_t i = 0; i < n; ++i) {
      in[i] = static_cast<std::uint8_t>(n * 16 + i);
    }
    ASSERT_EQ(tpp_link_handover_put(queue.get(), in, n), TPP_LINK_OK);
    std::uint32_t len = 0;
    ASSERT_EQ(tpp_link_handover_get(queue.get(), out, sizeof out, &len), TPP_LINK_OK);
    ASSERT_EQ(len, n);
    EXPECT_EQ(std::memcmp(in, out, n), 0);
  }
}

TEST(Handover, OneProducerKeepsItsOrderAndAFullQueueLosesNothing) {
  Queue queue(8, 4);
  EXPECT_EQ(queue.Take(), -1);
  for (std::uint32_t i = 0; i < 8; ++i) {
    EXPECT_EQ(queue.Put(100 + i), TPP_LINK_OK);
  }
  EXPECT_EQ(queue.Put(999), TPP_LINK_E_WOULD_BLOCK);  // full: refused, not dropped from the queue
  EXPECT_EQ(queue.Put(998), TPP_LINK_E_WOULD_BLOCK);
  for (std::uint32_t i = 0; i < 8; ++i) {
    EXPECT_EQ(queue.Take(), 100 + i);  // all eight, in order
  }
  EXPECT_EQ(queue.Take(), -1);
  EXPECT_EQ(queue.Put(7), TPP_LINK_OK);  // room again
  EXPECT_EQ(queue.Take(), 7);
}

TEST(Handover, ManyLapsAgreeWithAModel) {
  Queue queue(4, 4);
  std::deque<std::uint32_t> model;
  std::uint32_t next = 0, rng = 12345;
  for (int step = 0; step < 100000; ++step) {
    rng = rng * 1664525U + 1013904223U;
    if ((rng >> 16) % 3 != 0) {
      const bool room = model.size() < 4;
      EXPECT_EQ(queue.Put(next), room ? TPP_LINK_OK : TPP_LINK_E_WOULD_BLOCK);
      if (room) {
        model.push_back(next++);
      }
    } else {
      const std::int64_t got = queue.Take();
      if (model.empty()) {
        EXPECT_EQ(got, -1);
      } else {
        EXPECT_EQ(got, model.front());
        model.pop_front();
      }
    }
  }
}

// Four producers put {producer, number, a pattern of both} into a small queue and spin on a full one; one consumer reads. Every
// record must arrive once, whole, and in the order its producer put it.
TEST(Handover, FourProducersOneConsumerLoseNothingAndKeepTheOrderPerProducer) {
  constexpr std::uint32_t kProducers = 4, kEach = 40000;
  struct Rec {
    std::uint32_t producer, number, check[4];
  };
  Queue queue(16, sizeof(Rec));
  std::atomic<bool> go{false};
  std::vector<std::thread> threads;
  threads.reserve(kProducers);
  for (std::uint32_t p = 0; p < kProducers; ++p) {
    threads.emplace_back([&, p] {
      while (!go.load()) {
        std::this_thread::yield();
      }
      for (std::uint32_t n = 0; n < kEach; ++n) {
        Rec r{p, n, {}};
        for (std::uint32_t& c : r.check) {
          c = p * 0x01010101U ^ n;
        }
        while (tpp_link_handover_put(queue.get(), &r, sizeof r) == TPP_LINK_E_WOULD_BLOCK) {
          std::this_thread::yield();
        }
      }
    });
  }
  std::uint32_t seen[kProducers] = {};
  std::uint32_t total = 0, idle = 0;
  go = true;
  while (total < kProducers * kEach && idle < 20000000) {
    Rec r{};
    std::uint32_t len = 0;
    ASSERT_EQ(tpp_link_handover_get(queue.get(), &r, sizeof r, &len), TPP_LINK_OK);
    if (len == 0) {
      ++idle;
      std::this_thread::yield();
      continue;
    }
    idle = 0;
    ASSERT_EQ(len, sizeof r);
    ASSERT_LT(r.producer, kProducers);
    ASSERT_EQ(r.number, seen[r.producer]) << "producer " << r.producer;  // once, and in order
    for (const std::uint32_t c : r.check) {
      ASSERT_EQ(c, r.producer * 0x01010101U ^ r.number);  // whole
    }
    ++seen[r.producer];
    ++total;
  }
  for (std::thread& t : threads) {
    t.join();
  }
  EXPECT_EQ(total, kProducers * kEach);
  for (const std::uint32_t s : seen) {
    EXPECT_EQ(s, kEach);
  }
  EXPECT_EQ(queue.Take(), -1);  // nothing extra
}

}  // namespace
