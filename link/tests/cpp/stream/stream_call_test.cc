// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/stream/stream_call_test.cc The three shapes of streaming calls
 * through the typed layer, spec.md section 7.7: a request stream and one reply (a sum),
 * one request and a reply stream (a count), and both streams (an echo that doubles). Two
 * links over the in-memory pair of rig.hpp, the clock by hand. Credit and failure:
 * stream_flow_test.cc. @ingroup link_tests */
#include <algorithm>

#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {
namespace {

/// What the sum method saw at the callee.
struct SumSeen {
  std::vector<Step> steps;           ///< Every step, in order.
  std::vector<std::uint32_t> items;  ///< The items, in order.
  std::uint32_t call_id = 0;         ///< The call.
};

TEST(StreamCall, ARequestStreamOfTwentyItemsAndOneReply) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  SumSeen s;
  std::uint32_t total = 0;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(p.a.serve(
      kSum, [&s, &total](Incoming<Interval>& in, Reply<Interval> reply) -> Status {
        s.steps.push_back(in.step);
        s.call_id = in.call_id;
        if (in.step == Step::Item) {
          s.items.push_back(in.value->ms), total += in.value->ms;
        }
        if (in.step == Step::End) {
          return reply.ok(Interval{total});  // WouldBlock: not yet, the layer runs the
                                             // step again at Ev::CanSend
        }
        return Status::Ok;
      }));
  Outcome<Interval> out;
  bool done = false;
  Result<RequestStreamCall<Interval>> c = p.b.call(
      kSum, 5000, [&out, &done](const Outcome<Interval>& o) { out = o, done = true; },
      p.now);
  ASSERT_TRUE(c);
  std::uint32_t next = 1;
  bool ended = false;
  EXPECT_TRUE(RunUntil(p, [&] {
    if (next <= 20 && c.value().send(Interval{next}, p.now)) {
      ++next;  // WouldBlock: no credit yet, or the channel is busy: try again
    }
    if (next > 20 && !ended) {
      ended = c.value().end(p.now).ok();
    }
    return done;
  }));
  ASSERT_TRUE(done);
  EXPECT_TRUE(out.ok());
  EXPECT_EQ(out.value.ms, 210U);
  EXPECT_EQ(s.items, Upto(20));  // in order, each once
  EXPECT_EQ(std::count(s.steps.begin(), s.steps.end(), Step::Start), 1);
  EXPECT_EQ(std::count(s.steps.begin(), s.steps.end(), Step::Item), 20);
  EXPECT_GE(std::count(s.steps.begin(), s.steps.end(), Step::End),
            1);  // more than once when the reply found no room and was tried again at
                 // Ev::CanSend
  EXPECT_TRUE(s.steps.front() == Step::Start && s.steps.back() == Step::End);
  EXPECT_FALSE(c.value().pending());
}

/// The state of a callee that counts: it sends 1..n as reply items when it can, then
/// finishes.
struct Counter {
  std::optional<StreamReply<Interval>> out;  ///< The right to answer.
  std::uint32_t n = 0, sent = 0;             ///< How many to send, how many were.
  /// Sends what the credit allows, then the REPLY.
  void Pump() {
    while (out && sent < n && out->send(Interval{sent + 1}).ok()) {
      ++sent;
    }
    if (out && sent == n && out->finish().ok()) {
      out.reset();
    }
  }
};

TEST(StreamCall, OneRequestAndAReplyStreamOfThirtyItems) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  Counter k;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(p.a.serve(
      kCount, [&k](Incoming<Interval>& in, StreamReply<Interval> out) -> Status {
        if (in.step != Step::Start) {
          return Status::Ok;
        }
        k.out = out;
        k.n = in.value->ms;
        k.Pump();
        return Status::Ok;
      }));
  std::vector<std::uint32_t> got;
  Rpc end = Rpc::Unknown;
  bool done = false;
  const Result<Call> c = p.b.call(
      kCount, Interval{30}, 5000,
      [&got](Incoming<Interval>& in) { got.push_back(in.value->ms); },
      [&end, &done](Rpc r) { end = r, done = true; }, p.now);
  ASSERT_TRUE(c);
  EXPECT_TRUE(RunUntil(p, [&] { return k.Pump(), done; }));
  EXPECT_TRUE(end == Rpc::Ok);
  EXPECT_EQ(got, Upto(30));  // every item before the REPLY
  EXPECT_EQ(k.sent, 30U);
}

TEST(StreamCall, BothStreamsEchoEveryItemDoubled) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(
      p.a.serve(kEcho, [](Incoming<Interval>& in, StreamReply<Interval> out) -> Status {
        if (in.step == Step::Item) {
          return out.send(Interval{in.value->ms * 2}).ok()
                     ? Status::Ok
                     : Status::Busy;  // Busy: send it again
        }
        return in.step == Step::End ? out.finish() : Status(Status::Ok);
      }));
  std::vector<std::uint32_t> got;
  bool done = false;
  Rpc end = Rpc::Unknown;
  Result<RequestStreamCall<Interval>> c = p.b.call(
      kEcho, 20000, [&got](Incoming<Interval>& in) { got.push_back(in.value->ms); },
      [&end, &done](Rpc r) { end = r, done = true; }, p.now);
  ASSERT_TRUE(c);
  std::uint32_t next = 1;
  bool ended = false;
  EXPECT_TRUE(RunUntil(
      p,
      [&] {
        if (next <= 25 && c.value().send(Interval{next}, p.now)) {
          ++next;
        }
        if (next > 25 && !ended) {
          ended = c.value().end(p.now).ok();
        }
        return done;
      },
      20000));
  EXPECT_TRUE(end == Rpc::Ok);
  ASSERT_EQ(got.size(), 25U);
  for (std::uint32_t i = 0; i < 25; ++i) {
    EXPECT_EQ(got[i], 2 * (i + 1));
  }
}

TEST(StreamCall, AUnaryCallStillWorksBesideTheStreams) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  ASSERT_TRUE(p.Open());
  constexpr Method<Interval, Interval> kPlain{.id = 35, .channel = 1};
  p.a.serve(kPlain, [](const Interval& r, Reply<Interval> reply) -> Status {
    return reply.ok(Interval{r.ms + 1}) ? Status::Ok : Status::Busy;
  });
  Outcome<Interval> out;
  const Result<Call> c = p.b.call(
      kPlain, Interval{41}, 500, [&out](const Outcome<Interval>& o) { out = o; }, p.now);
  ASSERT_TRUE(c);
  p.Settle();
  EXPECT_TRUE(out.ok());
  EXPECT_EQ(out.value.ms, 42U);
}

}  // namespace
}  // namespace tpp_test
