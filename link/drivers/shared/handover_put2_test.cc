// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/handover_put2_test.cc The two-part put of the hand-over
 * queue: one record made of a header and a body, copied one after the other so that the
 * caller needs no buffer for the whole. The same rules as put (full, bad arguments,
 * order), and four producer threads against one consumer. @ingroup link_shared */
#include <atomic>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/shared/handover.h"
#include "tpp/link.h"

namespace {

// A queue with its memory (aligned to 8, as init asks).
class Queue {
 public:
  Queue(std::uint32_t slots, std::uint32_t record_bytes)
      : mem_((tpp_link_handover_memory_size(slots, record_bytes) + 7) / 8) {
    EXPECT_EQ(tpp_link_handover_init(&q_, mem_.data(),
                                     static_cast<std::uint32_t>(mem_.size() * 8), slots,
                                     record_bytes),
              TPP_LINK_OK);
  }
  tpp_link_handover* get() {
    return &q_;
  }

 private:
  std::vector<std::uint64_t> mem_;
  tpp_link_handover q_ = {};
};

TEST(HandoverPut2, TheRecordIsTheHeaderThenTheBody) {
  Queue queue(4, 12);
  const std::uint8_t head[3] = {0xA1, 0xA2, 0xA3}, body[5] = {1, 2, 3, 4, 5};
  ASSERT_EQ(tpp_link_handover_put2(queue.get(), head, 3, body, 5), TPP_LINK_OK);
  std::uint8_t out[12] = {};
  std::uint32_t len = 0;
  ASSERT_EQ(tpp_link_handover_get(queue.get(), out, sizeof out, &len), TPP_LINK_OK);
  ASSERT_EQ(len, 8u);
  const std::uint8_t want[8] = {0xA1, 0xA2, 0xA3, 1, 2, 3, 4, 5};
  EXPECT_EQ(std::memcmp(out, want, 8), 0);
}

TEST(HandoverPut2, AnEmptyBodyIsARecordOfTheHeader) {
  Queue queue(4, 8);
  const std::uint8_t head[4] = {9, 8, 7, 6};
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), head, 4, nullptr, 0),
            TPP_LINK_OK);  // the body may be NULL with no length
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), head, 4, head, 0), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_handover_put(queue.get(), head, 4),
            TPP_LINK_OK);  // put is put2 with no body
  for (int i = 0; i < 3; ++i) {
    std::uint8_t out[8] = {};
    std::uint32_t len = 0;
    ASSERT_EQ(tpp_link_handover_get(queue.get(), out, sizeof out, &len), TPP_LINK_OK);
    ASSERT_EQ(len, 4u);
    EXPECT_EQ(std::memcmp(out, head, 4), 0);
  }
}

TEST(HandoverPut2, TheWholeRecordIsAtMostWhatTheQueueWasMadeFor) {
  Queue queue(4, 8);
  std::uint8_t a[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), a, 3, a + 3, 5),
            TPP_LINK_OK);  // exactly 8
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), a, 8, a, 1),
            TPP_LINK_E_INVALID_ARGUMENT);  // 9: the parts fit alone, the whole does not
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), a, 4, a, 5), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), a, 9, nullptr, 0),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), a, 0, a, 4),
            TPP_LINK_E_INVALID_ARGUMENT);  // the header is never empty
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), nullptr, 3, a, 3),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), a, 3, nullptr, 3),
            TPP_LINK_E_INVALID_ARGUMENT);  // a body length needs a body
  EXPECT_EQ(tpp_link_handover_put2(nullptr, a, 3, a, 3), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), a, 0xFFFFFFFFu, a, 2),
            TPP_LINK_E_INVALID_ARGUMENT);  // no overflow of the sum
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), a, 3, a, 0xFFFFFFFFu),
            TPP_LINK_E_INVALID_ARGUMENT);
  std::uint8_t out[8];
  std::uint32_t len = 0;
  ASSERT_EQ(tpp_link_handover_get(queue.get(), out, sizeof out, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 8u);  // only the first record is there: the refused ones queued nothing
  ASSERT_EQ(tpp_link_handover_get(queue.get(), out, sizeof out, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 0u);
  tpp_link_handover zero = {};  // never made
  EXPECT_EQ(tpp_link_handover_put2(&zero, a, 3, a, 3), TPP_LINK_E_BAD_STATE);
}

TEST(HandoverPut2, AFullQueueRefusesAndLosesNothing) {
  Queue queue(4, 6);
  for (std::uint8_t i = 0; i < 4; ++i) {
    const std::uint8_t head[2] = {i, 0x77}, body[3] = {static_cast<std::uint8_t>(i + 10),
                                                       static_cast<std::uint8_t>(i + 20),
                                                       static_cast<std::uint8_t>(i + 30)};
    ASSERT_EQ(tpp_link_handover_put2(queue.get(), head, 2, body, 3), TPP_LINK_OK);
  }
  const std::uint8_t more[2] = {99, 99};
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), more, 2, more, 2),
            TPP_LINK_E_WOULD_BLOCK);
  EXPECT_EQ(tpp_link_handover_put(queue.get(), more, 2), TPP_LINK_E_WOULD_BLOCK);
  for (std::uint8_t i = 0; i < 4; ++i) {  // all four, whole and in order
    std::uint8_t out[6] = {};
    std::uint32_t len = 0;
    ASSERT_EQ(tpp_link_handover_get(queue.get(), out, sizeof out, &len), TPP_LINK_OK);
    ASSERT_EQ(len, 5u);
    const std::uint8_t want[5] = {i, 0x77, static_cast<std::uint8_t>(i + 10),
                                  static_cast<std::uint8_t>(i + 20),
                                  static_cast<std::uint8_t>(i + 30)};
    EXPECT_EQ(std::memcmp(out, want, 5), 0);
  }
  EXPECT_EQ(tpp_link_handover_put2(queue.get(), more, 2, more, 2),
            TPP_LINK_OK);  // room again after the reads
}

// Four producers put a header {producer, number} and a body of a pattern of both (of a
// length that varies) into a small queue with put2 and spin on a full one, and sometimes
// put a whole record with put: one consumer reads. Every record must arrive once, whole,
// and in the order its producer put it.
TEST(HandoverPut2, FourProducersOneConsumerLoseNothingAndKeepTheOrderPerProducer) {
  constexpr std::uint32_t kProducers = 4, kEach = 40000, kBody = 12;
  struct Head {
    std::uint32_t producer, number;
  };
  Queue queue(16, sizeof(Head) + std::size_t{kBody} * 4);
  std::atomic<bool> go{false};
  std::vector<std::thread> threads;
  threads.reserve(kProducers);
  for (std::uint32_t p = 0; p < kProducers; ++p) {
    threads.emplace_back([&, p] {
      while (!go.load()) {
        std::this_thread::yield();
      }
      for (std::uint32_t n = 0; n < kEach; ++n) {
        const Head head{p, n};
        std::uint32_t body[kBody];
        const std::uint32_t words = n % (kBody + 1);  // 0..12 words: the empty body too
        for (std::uint32_t i = 0; i < words; ++i) {
          body[i] = p * 0x01010101U ^ n ^ i;
        }
        for (;;) {
          std::int32_t rc;
          if (n % 7 == 3) {  // a whole record, one put
            std::uint8_t whole[sizeof(Head) + std::size_t{kBody} * 4];
            std::memcpy(whole, &head, sizeof head);
            std::memcpy(whole + sizeof head, body, std::size_t{words} * 4);
            rc = tpp_link_handover_put(
                queue.get(), whole,
                static_cast<std::uint32_t>(sizeof head + std::size_t{words} * 4));
          } else {
            rc = tpp_link_handover_put2(queue.get(), &head, sizeof head,
                                        words == 0 ? nullptr : body, words * 4);
          }
          if (rc != TPP_LINK_E_WOULD_BLOCK) {
            break;
          }
          std::this_thread::yield();
        }
      }
    });
  }
  std::uint32_t seen[kProducers] = {};
  std::uint32_t total = 0, idle = 0;
  go = true;
  while (total < kProducers * kEach && idle < 20000000) {
    std::uint8_t buf[sizeof(Head) + std::size_t{kBody} * 4];
    std::uint32_t len = 0;
    ASSERT_EQ(tpp_link_handover_get(queue.get(), buf, sizeof buf, &len), TPP_LINK_OK);
    if (len == 0) {
      ++idle;
      std::this_thread::yield();
      continue;
    }
    idle = 0;
    Head head;
    ASSERT_GE(len, sizeof head);
    std::memcpy(&head, buf, sizeof head);
    ASSERT_LT(head.producer, kProducers);
    ASSERT_EQ(head.number, seen[head.producer])
        << "producer " << head.producer;  // once, and in order
    const std::uint32_t words = head.number % (kBody + 1);
    ASSERT_EQ(len, sizeof head + std::size_t{words} *
                                     4);  // whole: the body is exactly what was put
    for (std::uint32_t i = 0; i < words; ++i) {
      std::uint32_t w;
      std::memcpy(&w, buf + sizeof head + std::size_t{i} * 4, 4);
      ASSERT_EQ(w, head.producer * 0x01010101U ^ head.number ^ i);
    }
    ++seen[head.producer];
    ++total;
  }
  for (std::thread& t : threads) {
    t.join();
  }
  EXPECT_EQ(total, kProducers * kEach);
  for (const std::uint32_t s : seen) {
    EXPECT_EQ(s, kEach);
  }
  std::uint8_t buf[sizeof(Head) + std::size_t{kBody} * 4];
  std::uint32_t len = 99;
  ASSERT_EQ(tpp_link_handover_get(queue.get(), buf, sizeof buf, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 0u);  // nothing extra
}

}  // namespace
