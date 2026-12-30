// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/api/table_test.cc The handler table of LinkBase
 * (generator.md 12.13.3): a second serve of an id is refused and keeps the first, a
 * second subscriber of a topic replaces the first, retire costs one entry once, reserve
 * is all or nothing and an id it holds answers NoHandler until a handler takes it, and
 * the link knows the numbers of its Config. @ingroup link_tests */
#include "link/tests/support/features.h"
#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/cpp/rig/stream_rig.hpp"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {
namespace {

constexpr Topic<Reading> kTopic{.id = 32, .channel = 1, .acknowledged = true};
constexpr Method<Interval, Interval> kSet{.id = 33, .channel = 2};

/// What the tests saw.
struct Seen {
  int first = 0;             ///< Runs of the first handler.
  int second = 0;            ///< Runs of the second handler.
  std::vector<Rpc> results;  ///< Final statuses of acknowledged publishes and of calls.
};

/// Calls kSet from b and records the final status in s.
void CallSet(Pair<>& p, Seen& s, Call& keep) {
  Result<Call> c = p.b.call(
      kSet, Interval{1}, 500,
      [&s](const Outcome<Interval>& o) { s.results.push_back(o.status); }, p.now);
  ASSERT_TRUE(c);
  keep = std::move(c.value());
  p.Settle();
}

TEST(Table, ASecondServeOfAnIdIsRefusedAndTheFirstHandlerStays) {
  Pair<> p;
  Seen s;
  Call keep;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(p.a.serve(kSet,
                      [&s](const Interval&, Reply<Interval> r) -> Status {
                        ++s.first;
                        return r.ok(Interval{1}) ? Status::Ok : Status::Busy;
                      }),
            Ok);
  EXPECT_ST(p.a.serve(kSet,
                      [&s](const Interval&, Reply<Interval> r) -> Status {
                        ++s.second;
                        return r.ok(Interval{2}) ? Status::Ok : Status::Busy;
                      }),
            InvalidArgument);
  CallSet(p, s, keep);
  EXPECT_EQ(s.first, 1);
  EXPECT_EQ(s.second, 0);
  ASSERT_EQ(s.results.size(), 1U);
  EXPECT_TRUE(s.results[0] == Rpc::Ok);
}

TEST(Table, AnIdIsOneKindOfHandler) {
  Pair<> p;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(p.a.on(kTopic, [](const Reading&) {}), Ok);
  EXPECT_ST(p.a.serve(Method<Interval, Interval>{.id = 32, .channel = 1},
                      [](const Interval&, Reply<Interval>) {}),
            InvalidArgument);
  EXPECT_ST(p.a.serve(kSet, [](const Interval&, Reply<Interval>) {}), Ok);
  EXPECT_ST(p.a.on(Topic<Reading>{.id = 33, .channel = 1}, [](const Reading&) {}),
            InvalidArgument);
}

TEST(Table, ASecondSubscriberOfATopicReplacesTheFirst) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(p.a.on(kTopic, [&s](const Reading&) { ++s.first; }), Ok);
  EXPECT_ST(p.a.on(kTopic, [&s](const Reading&) { ++s.second; }), Ok);
  EXPECT_ST(
      p.b.publish(kTopic, Reading{}, p.now, [&s](Rpc r) { s.results.push_back(r); }), Ok);
  p.Settle();
  EXPECT_EQ(s.first, 0);
  EXPECT_EQ(s.second, 1);
}

TEST(Table, ASecondServeOfAStreamIsRefusedForEachShape) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  ASSERT_TRUE(p.Open());
  const auto sum = [](Incoming<Interval>&, Reply<Interval>) {};
  const auto count = [](Incoming<Interval>&, StreamReply<Interval>) {};
  EXPECT_ST(p.a.serve(kSum, sum), Ok);
  EXPECT_ST(p.a.serve(kSum, sum), InvalidArgument);
  EXPECT_ST(p.a.serve(kCount, count), Ok);
  EXPECT_ST(p.a.serve(kCount, count), InvalidArgument);
  EXPECT_ST(p.a.serve(kEcho, count), Ok);
  EXPECT_ST(p.a.serve(kEcho, count), InvalidArgument);
  EXPECT_ST(
      p.a.serve(RequestStreamMethod<Interval, Interval>{.id = 33, .channel = 1}, sum),
      InvalidArgument);  // 33 is kCount
}

TEST(Table, RetireTakesOneEntryOnceAndAServeOfARetiredIdIsUnknown) {
  Pair<Limits{.max_packet = 244,
              .mtu = 20,
              .channels = 4,
              .max_message = 256,
              .rx_slots = 2,
              .tx_slots = 2,
              .max_calls = 2,
              .handlers = 2}>
      p;
  EXPECT_ST(p.a.retire(40), Ok);
  EXPECT_ST(p.a.retire(40), Ok);  // a second retire of an id is Ok and takes no entry
  EXPECT_ST(p.a.serve(Method<Interval, Interval>{.id = 40, .channel = 2},
                      [](const Interval&, Reply<Interval>) {}),
            UnknownId);
  EXPECT_ST(p.a.retire(41), Ok);
  EXPECT_ST(p.a.retire(42), BufferTooSmall);  // two entries: 40 and 41
  EXPECT_ST(p.a.retire(7), InvalidArgument);  // not an id of the table
}

TEST(Table, TheLinkKnowsTheNumbersOfItsConfig) {
  const Pair<> p(MakeConfig(4, 0xBEEF), MakeConfig(9, 0xCAFE));
  EXPECT_EQ(p.a.names_count(), 4U);
  EXPECT_EQ(p.a.names_digest(), 0xBEEFU);
  EXPECT_EQ(p.a.schema_digest(), 0x1234U);
  EXPECT_EQ(p.b.names_count(), 9U);
  EXPECT_EQ(p.b.names_digest(), 0xCAFEU);
}

TEST(Table, AReservedIdAnswersNoHandlerUntilAHandlerTakesIt) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  const std::uint32_t ids[] = {32, 33};
  const std::uint32_t retired[] = {34};
  EXPECT_ST(p.a.reserve(ids, retired), Ok);
  EXPECT_ST(
      p.b.publish(kTopic, Reading{}, p.now, [&s](Rpc r) { s.results.push_back(r); }), Ok);
  p.Settle();
  ASSERT_EQ(s.results.size(), 1U);
  EXPECT_TRUE(s.results[0] == Rpc::Unimplemented);  // reserved, no handler yet
  EXPECT_ST(p.a.on(kTopic, [&s](const Reading&) { ++s.first; }),
            Ok);  // takes the reserved entry
  EXPECT_ST(p.a.serve(kSet,
                      [&s](const Interval&, Reply<Interval> r) -> Status {
                        ++s.second;
                        return r.ok(Interval{1}) ? Status::Ok : Status::Busy;
                      }),
            Ok);
  EXPECT_ST(p.a.serve(kSet, [](const Interval&, Reply<Interval>) {}), InvalidArgument);
  EXPECT_ST(p.a.retire(34), Ok);  // already retired by reserve: no entry
  EXPECT_ST(p.a.serve(Method<Interval, Interval>{.id = 34, .channel = 2},
                      [](const Interval&, Reply<Interval>) {}),
            UnknownId);
}

TEST(Table, ReserveIsAllOrNothing) {
  Pair<Limits{.max_packet = 244,
              .mtu = 20,
              .channels = 4,
              .max_message = 256,
              .rx_slots = 2,
              .tx_slots = 2,
              .max_calls = 2,
              .handlers = 3}>
      p;
  const std::uint32_t four[] = {32, 33, 34, 35};
  const std::uint32_t three[] = {32, 33, 34};
  const std::uint32_t one[] = {40};
  EXPECT_ST(p.a.reserve(four), BufferTooSmall);
  EXPECT_ST(p.a.reserve(three), Ok);                // nothing was kept by the refused one
  EXPECT_ST(p.a.reserve(three), InvalidArgument);   // a second Use of the same service
  EXPECT_ST(p.a.reserve(one), BufferTooSmall);      // the table is full
  EXPECT_ST(p.a.reserve({}, one), BufferTooSmall);  // a retired id needs an entry too
  const std::uint32_t bad[] = {7};
  EXPECT_ST(p.a.reserve(bad), InvalidArgument);
}

TEST(Table, ReserveRefusesAnIdThatIsRetiredOrHasAHandler) {
  Pair<> p;
  const std::uint32_t ids[] = {32};
  EXPECT_ST(p.a.retire(32), Ok);
  EXPECT_ST(p.a.reserve(ids), UnknownId);
  EXPECT_ST(p.a.serve(kSet, [](const Interval&, Reply<Interval>) {}), Ok);
  const std::uint32_t served[] = {33};
  EXPECT_ST(p.a.reserve(served), InvalidArgument);
}

}  // namespace
}  // namespace tpp_test
