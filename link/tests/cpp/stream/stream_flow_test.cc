// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/stream/stream_flow_test.cc Credit, failure and the end of a
 * streaming call through the typed layer: the window and consume, keep(), STREAM_FAILED
 * at the handler, a cancel, a lost session and the slots that must come back, items that
 * do not decode. Two links over the pair of rig.hpp. @ingroup link_tests */
#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {
namespace {

TEST(StreamFlow, TheWindowStopsTheSenderUntilTheApplicationConsumes) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  std::vector<std::uint32_t> items;
  std::uint32_t call_id = 0;
  Events eb;
  ASSERT_TRUE(p.Open());
  p.b.on_event([&eb](const Event& e) { eb.all.push_back(e); });
  ASSERT_TRUE(p.a.serve(
      kSum, [&items, &call_id](Incoming<Interval>& in, Reply<Interval>) -> Status {
        call_id = in.call_id;
        if (in.step == Step::Item) {
          items.push_back(in.value->ms),
              in.keep();  // taken, but the application is not done with it
        }
        return Status::Ok;
      }));
  Result<RequestStreamCall<Interval>> c =
      p.b.call(kSum, 60000, [](const Outcome<Interval>&) {}, p.now);
  ASSERT_TRUE(c);
  std::uint32_t accepted = 0;
  for (std::uint32_t i = 1; i <= 10; ++i) {
    p.Settle();  // the item in flight is acknowledged: only the credit can stop the next
    if (!c.value().send(Interval{i}, p.now)) {
      break;
    }
    ++accepted;
  }
  EXPECT_EQ(accepted, 4U);  // the window of the callee
  p.Settle();
  EXPECT_EQ(items.size(), 4U);
  p.Run(200);
  EXPECT_ST(c.value().send(Interval{5}, p.now),
            WouldBlock);  // nothing was consumed: no grant
  const int can = eb.Count(Ev::CanSend);
  EXPECT_ST(p.a.consume(Side::Callee, call_id, 9, p.now),
            InvalidArgument);  // more than was delivered
  EXPECT_ST(p.a.consume(Side::Callee, call_id, 2, p.now), Ok);
  p.Settle();
  EXPECT_GT(eb.Count(Ev::CanSend),
            can);  // the grant raised the limit: the sender may try again
  EXPECT_ST(c.value().send(Interval{5}, p.now), Ok);
  p.Settle();
  EXPECT_ST(c.value().send(Interval{6}, p.now), Ok);
  p.Settle();
  EXPECT_ST(c.value().send(Interval{7}, p.now),
            WouldBlock);  // consumed 2, window 4: the limit is 6
  EXPECT_EQ(items, (std::vector<std::uint32_t>{1, 2, 3, 4, 5, 6}));
}

TEST(StreamFlow, TheReplyStreamIsStoppedByTheCallersWindowToo) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  std::optional<StreamReply<Interval>> out;
  Events ea;
  std::uint32_t id = 0, got = 0;
  ASSERT_TRUE(p.Open());
  p.a.on_event([&ea](const Event& e) { ea.all.push_back(e); });
  ASSERT_TRUE(p.a.serve(
      kCount, [&out](Incoming<Interval>& in, StreamReply<Interval> r) -> Status {
        if (in.step == Step::Start) {
          out = r;
        }
        return Status::Ok;
      }));
  const Result<Call> c = p.b.call(
      kCount, Interval{0}, 60000,
      [&id, &got](Incoming<Interval>& in) { id = in.call_id, ++got, in.keep(); },
      [](Rpc) {}, p.now);
  ASSERT_TRUE(c);
  p.Settle();
  ASSERT_TRUE(out.has_value());
  std::uint32_t sent = 0;
  for (; sent < 10; ++sent) {
    p.Settle();
    if (!out.value().send(Interval{sent + 1}).ok()) {
      break;
    }
  }
  EXPECT_EQ(sent, 4U);
  p.Settle();
  EXPECT_EQ(got, 4U);
  EXPECT_ST(out.value().send(Interval{5}), WouldBlock);
  EXPECT_ST(p.b.consume(Side::Caller, id, 4, p.now), Ok);
  p.Settle();
  EXPECT_GE(ea.Count(Ev::CanSend), 1);
  EXPECT_ST(out.value().send(Interval{5}), Ok);
}

TEST(StreamFlow, AReplyItemTheCallerRefusesIsToldToTheHandlerAsFailed) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  std::vector<Step> steps;
  Rpc seen = Rpc::Ok, end = Rpc::Ok;
  bool done = false;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(p.a.serve(
      kCount,
      [&steps, &seen](Incoming<Interval>& in, StreamReply<Interval> out) -> Status {
        steps.push_back(in.step);
        if (in.step == Step::Start) {
          return out.send(Interval{1}).ok() ? Status::Ok : Status::Busy;
        }
        if (in.step == Step::Failed) {
          return seen = in.status, out.fail(in.status);  // the handler decides: it ends
                                                         // the call with that status
        }
        return Status::Ok;
      }));
  const Result<Call> c = p.b.call(
      kCount, Interval{1}, 5000, [](Incoming<Interval>&) { return Status::NoHandler; },
      [&end, &done](Rpc r) { end = r, done = true; }, p.now);
  ASSERT_TRUE(c);
  EXPECT_TRUE(RunUntil(p, [&] { return done; }));
  EXPECT_TRUE(seen ==
              Rpc::Unimplemented);  // NO_HANDLER is UNIMPLEMENTED (spec.md section 7.5)
  EXPECT_TRUE(end == Rpc::Unimplemented);
  ASSERT_EQ(steps.size(), 2U);
  EXPECT_TRUE(steps[0] == Step::Start && steps[1] == Step::Failed);
}

TEST(StreamFlow, ACancelOrALostSessionFreesTheSlots) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;  // max_calls 2: four slots
  int starts = 0;
  Events ea;
  ASSERT_TRUE(p.Open());
  p.a.on_event([&ea](const Event& e) { ea.all.push_back(e); });
  ASSERT_TRUE(
      p.a.serve(kSum, [&starts](Incoming<Interval>& in, Reply<Interval>) -> Status {
        starts += in.step == Step::Start ? 1 : 0;
        return Status::Ok;
      }));
  for (int i = 0; i < 6; ++i) {  // more calls than slots: the slot of each cancelled call
                                 // must be free again
    Result<RequestStreamCall<Interval>> c =
        p.b.call(kSum, 60000, [](const Outcome<Interval>&) {}, p.now);
    ASSERT_TRUE(c) << i;
    p.Settle();
    EXPECT_ST(c.value().cancel(p.now), Ok);
    p.Settle();
  }
  EXPECT_EQ(starts, 6);
  EXPECT_EQ(ea.Count(Ev::CallCancelled), 6);
  const Result<RequestStreamCall<Interval>> open1 = p.b.call(
      kSum, 60000, [](const Outcome<Interval>&) {},
      p.now);  // a handle that is dropped cancels its call
  ASSERT_TRUE(open1);
  p.Settle();  // the channel carries one request at a time: the first is acknowledged
               // before the second
  const Result<RequestStreamCall<Interval>> open2 =
      p.b.call(kSum, 60000, [](const Outcome<Interval>&) {}, p.now);
  ASSERT_TRUE(open2);
  p.Settle();
  EXPECT_EQ(starts, 8);  // both slots of the callee that serve the calls are in use
  p.pb.up = false;  // b's link goes down and up again: a new session, a sees the restart
                    // as Ev::Lost
  p.Run(1);
  p.pb.up = true;
  ASSERT_TRUE(RunUntil(
      p, [&] { return p.a.state() == State::Open && p.b.state() == State::Open; }));
  EXPECT_GE(ea.Count(Ev::Lost), 1);
  const Result<RequestStreamCall<Interval>> again =
      p.b.call(kSum, 60000, [](const Outcome<Interval>&) {}, p.now);
  EXPECT_TRUE(again);
  p.Settle();
  EXPECT_EQ(starts, 9);
}

TEST(StreamFlow, ABadItemOrARequestWithAPayloadFailsTheCallWithInvalidArgument) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  int items = 0;
  Outcome<Interval> out, plain;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(
      p.a.serve(kSum, [&items](Incoming<Interval>& in, Reply<Interval>) -> Status {
        items += in.step == Step::Item ? 1 : 0;
        return Status::Ok;
      }));
  Result<RequestStreamCall<Interval>> c =
      p.b.call(kSum, 5000, [&out](const Outcome<Interval>& o) { out = o; }, p.now);
  ASSERT_TRUE(c);
  p.Settle();
  constexpr std::byte kBad[1] = {std::byte{0xFF}};  // not an Interval
  EXPECT_ST(p.b.send_item(c.value().id(), kBad, p.now), Ok);
  p.Settle();
  EXPECT_TRUE(out.status == Rpc::InvalidArgument);  // the item was answered MALFORMED
  EXPECT_EQ(items, 0);
  constexpr Method<Interval, Interval> unary{
      .id = 32,
      .channel =
          1};  // the same id, called as if it were unary: the REQUEST has a payload
  const Result<Call> d = p.b.call(
      unary, Interval{1}, 5000, [&plain](const Outcome<Interval>& o) { plain = o; },
      p.now);
  ASSERT_TRUE(d);
  p.Settle();
  EXPECT_TRUE(plain.status == Rpc::InvalidArgument);
}

}  // namespace
}  // namespace tpp_test
