// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/trace/payload_test.cc No payload, no key (docs/tracing.md section 4,
 * docs/tracing-tests.md T5): the event is a fixed list of numbers; payloads of a
 * recognisable pattern, sent whole and in fragments, in calls, publishes and streams,
 * leave no byte of the pattern in any event. @ingroup link_tests */
#include <cstring>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/trace/rig.h"

namespace tpp_test {
namespace {

constexpr std::uint32_t kCh = 2, kPubCh = 1, kMethod = 33;
constexpr std::uint8_t kPattern = 0xA5;

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
static_assert(sizeof(tpp_link_trace) == 88,
              "the event is 2 + 1 words, one handle, a time and sixteen numbers: no room "
              "for a payload or a key");
#elif UINTPTR_MAX == 0xFFFFFFFFu
static_assert(sizeof(tpp_link_trace) == 80,
              "the event is 2 + 1 words, one handle, a time and sixteen numbers: no room "
              "for a payload or a key");
#endif

/// The longest run of the pattern in the bytes of every event of the logs, the one
/// pointer of an event (the link handle) cleared first.
std::size_t LongestRun(const std::vector<const Log*>& logs) {
  std::size_t best = 0;
  for (const Log* l : logs) {
    for (tpp_link_trace e : l->ev) {
      e.link = nullptr;
      const auto* b = reinterpret_cast<const std::uint8_t*>(&e);
      std::size_t run = 0;
      for (std::size_t i = 0; i < sizeof e; ++i) {
        run = b[i] == kPattern ? run + 1 : 0, best = run > best ? run : best;
      }
    }
  }
  return best;
}

TEST(TracePayload, NoEventHoldsAByteOfAPayloadWholeOrInFragments) {
  Pair p(TPP_LINK_TRACE_ALL);
  p.a.body.assign(100, kPattern);  // a fragmented message: the unit is 20 bytes
  p.b.body.assign(100, kPattern);
  ASSERT_TRUE(p.Open(true));
  std::uint32_t id = 0;
  ASSERT_EQ(p.a.Call(kCh, kMethod, 5000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(p.b.Reply(id, p.now), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(p.a.Publish(kPubCh, kMethod, true, p.now), TPP_LINK_OK);
  ASSERT_EQ(p.a.Publish(kPubCh, kMethod, false, p.now), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(p.a.Call(kCh, kMethod, 5000, p.now, &id), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(tpp_link_send_item(p.a.l(), id, p.a.body.data(), 100, p.now), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(tpp_link_send_ritem(p.b.l(), id, p.b.body.data(), 100, p.now), TPP_LINK_OK);
  p.Settle();
  EXPECT_GT(p.a.log.ev.size() + p.b.log.ev.size(), 60U);  // there was something to read
  bool sized = false;
  for (const tpp_link_trace& e : p.a.log.ev) {
    sized = sized || (e.code == TPP_LINK_TR_START && e.size == 100U);
  }
  EXPECT_TRUE(sized);  // the size of the payload is in the event, and only the size
  EXPECT_LT(LongestRun({&p.a.log, &p.b.log}), 4U);
  for (const Log* l : {&p.a.log, &p.b.log}) {
    for (const tpp_link_trace& e : l->ev) {
      EXPECT_EQ(e.struct_size, sizeof(tpp_link_trace));
      EXPECT_EQ(e.link,
                l == &p.a.log ? p.a.l() : p.b.l());  // the one pointer of an event is the
                                                     // handle of the link it belongs to
    }
  }
}

}  // namespace
}  // namespace tpp_test
