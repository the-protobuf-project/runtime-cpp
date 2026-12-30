// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/call/fail_ok_test.cc Failing a served call with Rpc::Ok is
 * refused: Reply::fail and StreamReply::fail send nothing and answer InvalidArgument, and
 * the call stays open, so the handler can still answer it. A failure with Ok would be an
 * answer with no payload, which finish() and ok() are for. Two links over the pair of
 * rig.hpp. @ingroup link_tests */
#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {
namespace {

constexpr Method<Interval, Interval> kUnary{.id = 35, .channel = 1};

TEST(FailWithOk, AReplyOfAUnaryCallRefusesItAndStaysOpen) {
  TPP_SKIP_WITHOUT_CALLS();
  Pair<> p;
  Status refused = Status::Ok, answered = Status::BadState;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(p.a.serve(kUnary, [&](const Interval&, Reply<Interval> r) -> Status {
    refused = r.fail(Rpc::Ok);
    answered = r.ok(Interval{7});  // still open: the real answer is taken
    return Status::Ok;
  }));
  Outcome<Interval> out;
  bool done = false;
  const Result<Call> c = p.b.call(
      kUnary, Interval{1}, 5000,
      [&](const Outcome<Interval>& o) { out = o, done = true; }, p.now);
  ASSERT_TRUE(c);
  EXPECT_TRUE(RunUntil(p, [&] { return done; }));
  EXPECT_ST(refused, InvalidArgument);
  EXPECT_ST(answered, Ok);
  EXPECT_TRUE(out.ok());
  EXPECT_EQ(out.value.ms, 7U);  // the reply of ok(), not an empty one
}

TEST(FailWithOk, AReplyOfAUnaryCallStillFailsWithAnotherStatus) {
  TPP_SKIP_WITHOUT_CALLS();
  Pair<> p;
  Status refused = Status::Ok, failed = Status::BadState;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(p.a.serve(kUnary, [&](const Interval&, Reply<Interval> r) -> Status {
    refused = r.fail(Rpc::Ok);
    failed = r.fail(Rpc::Unimplemented);
    return Status::Ok;
  }));
  Outcome<Interval> out;
  bool done = false;
  const Result<Call> c = p.b.call(
      kUnary, Interval{1}, 5000,
      [&](const Outcome<Interval>& o) { out = o, done = true; }, p.now);
  ASSERT_TRUE(c);
  EXPECT_TRUE(RunUntil(p, [&] { return done; }));
  EXPECT_ST(refused, InvalidArgument);
  EXPECT_ST(failed, Ok);
  EXPECT_TRUE(out.status == Rpc::Unimplemented);
}

TEST(FailWithOk, AStreamReplyRefusesItAndFinishesOrFailsLater) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  Status refused = Status::Ok, finished = Status::BadState;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(
      p.a.serve(kCount, [&](Incoming<Interval>& in, StreamReply<Interval> out) -> Status {
        if (in.step != Step::Start) {
          return Status::Ok;
        }
        refused = out.fail(Rpc::Ok);
        finished = out.finish();  // the call is still open
        return Status::Ok;
      }));
  Rpc end = Rpc::Unknown;
  bool done = false;
  const Result<Call> c = p.b.call(
      kCount, Interval{0}, 5000, [](Incoming<Interval>&) {},
      [&](Rpc r) { end = r, done = true; }, p.now);
  ASSERT_TRUE(c);
  EXPECT_TRUE(RunUntil(p, [&] { return done; }));
  EXPECT_ST(refused, InvalidArgument);
  EXPECT_ST(finished, Ok);
  EXPECT_TRUE(end == Rpc::Ok);
}

TEST(FailWithOk, ABothStreamsReplyAndARequestStreamReplyRefuseIt) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<> p;
  Status both = Status::Ok, sum = Status::Ok;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(p.a.serve(
      kEcho, [&both](Incoming<Interval>& in, StreamReply<Interval> out) -> Status {
        if (in.step == Step::Start) {
          both = out.fail(Rpc::Ok);
        }
        return in.step == Step::Start ? out.fail(Rpc::ResourceExhausted)
                                      : Status(Status::Ok);
      }));
  ASSERT_TRUE(
      p.a.serve(kSum, [&sum](Incoming<Interval>& in, Reply<Interval> r) -> Status {
        if (in.step == Step::End) {
          sum = r.fail(Rpc::Ok);
        }
        return in.step == Step::End ? r.fail(Rpc::ResourceExhausted) : Status(Status::Ok);
      }));
  Rpc e1 = Rpc::Unknown, e2 = Rpc::Unknown;
  const Result<RequestStreamCall<Interval>> echo =
      p.b.call(kEcho, 5000, [](Incoming<Interval>&) {}, [&e1](Rpc r) { e1 = r; }, p.now);
  ASSERT_TRUE(echo);
  p.Settle();
  Result<RequestStreamCall<Interval>> add =
      p.b.call(kSum, 5000, [&e2](const Outcome<Interval>& o) { e2 = o.status; }, p.now);
  ASSERT_TRUE(add);
  p.Settle();
  EXPECT_ST(add.value().end(p.now), Ok);
  EXPECT_TRUE(RunUntil(
      p, [&] { return e1 == Rpc::ResourceExhausted && e2 == Rpc::ResourceExhausted; }));
  EXPECT_ST(both, InvalidArgument);
  EXPECT_ST(sum, InvalidArgument);
}

}  // namespace
}  // namespace tpp_test
