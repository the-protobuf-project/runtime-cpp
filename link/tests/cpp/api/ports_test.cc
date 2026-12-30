// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/cpp/api/ports_test.cc The generic ports of a generated service (tpp/link/cpp/ports.hpp): each kind and side does what its LinkBase call does, an operation of the other side does not
 * compile, the default deadline is the descriptor's, and a Binding whose Use failed makes every operation answer why. Two links over the pair of rig.hpp. @ingroup link_tests */
#include "link/tests/cpp/rig/stream_rig.hpp"

/// Passes when expr (which may have commas of its own, as a template name has) is Status::code.
#define EXPECT_PORT(code, ...) EXPECT_TRUE((__VA_ARGS__) == Status::code)

namespace tpp_test {
namespace {

constexpr Topic<Reading> kTopic{.id = 32, .channel = 1};
constexpr Topic<Reading> kAcked{.id = 33, .channel = 1, .acknowledged = true};
constexpr Method<Interval, Interval> kSet{.id = 34, .channel = 2};
constexpr std::chrono::milliseconds kDeadline{300};
constexpr auto kNoop = [](const Interval&, Reply<Interval>) {};
constexpr auto kNoItems = [](Incoming<Interval>&) {};
constexpr auto kNoRpc = [](Rpc) {};
constexpr auto kNoOutcome = [](const Outcome<Interval>&) {};
constexpr auto kNoSum = [](Incoming<Interval>&, Reply<Interval>) {};
constexpr auto kNoStream = [](Incoming<Interval>&, StreamReply<Interval>) {};

/// The operations a port may have, as concepts: a requires-expression outside a template is a hard error, inside one an operation that does not exist is false.
template <class P>
concept CanSend = requires(P p) { p.Send(Reading{}, 0); };
template <class P>
concept CanSubscribe = requires(P p) { p.Subscribe([](const Reading&) {}); };
template <class P>
concept CanCallUnary = requires(P p) { p.Call(Interval{}, kNoOutcome, 0); };
template <class P>
concept CanServeUnary = requires(P p) { p.Serve(kNoop); };
template <class P>
concept CanCallClient = requires(P p) { p.Call(kNoOutcome, 0); };
template <class P>
concept CanServeClient = requires(P p) { p.Serve(kNoSum); };
template <class P>
concept CanCallServer = requires(P p) { p.Call(Interval{}, kNoItems, kNoRpc, 0); };
template <class P>
concept CanCallBidi = requires(P p) { p.Call(kNoItems, kNoRpc, 0); };
template <class P>
concept CanServeStream = requires(P p) { p.Serve(kNoStream); };

// A wrong call does not compile: a publisher cannot subscribe, a caller cannot serve, a callee cannot call; a Port can do both.
static_assert(CanSend<TopicPublisher<Reading>> && !CanSubscribe<TopicPublisher<Reading>>);
static_assert(CanSubscribe<TopicSubscriber<Reading>> && !CanSend<TopicSubscriber<Reading>>);
static_assert(CanSend<TopicPort<Reading>> && CanSubscribe<TopicPort<Reading>>);
static_assert(CanCallUnary<UnaryCaller<Interval, Interval>> && !CanServeUnary<UnaryCaller<Interval, Interval>>);
static_assert(CanServeUnary<UnaryCallee<Interval, Interval>> && !CanCallUnary<UnaryCallee<Interval, Interval>>);
static_assert(CanCallUnary<UnaryPort<Interval, Interval>> && CanServeUnary<UnaryPort<Interval, Interval>>);
static_assert(CanCallClient<ClientStreamCaller<Interval, Interval>> && !CanServeClient<ClientStreamCaller<Interval, Interval>>);
static_assert(CanServeClient<ClientStreamCallee<Interval, Interval>> && !CanCallClient<ClientStreamCallee<Interval, Interval>>);
static_assert(CanCallClient<ClientStreamPort<Interval, Interval>> && CanServeClient<ClientStreamPort<Interval, Interval>>);
static_assert(CanCallServer<ServerStreamCaller<Interval, Interval>> && !CanServeStream<ServerStreamCaller<Interval, Interval>>);
static_assert(CanServeStream<ServerStreamCallee<Interval, Interval>> && !CanCallServer<ServerStreamCallee<Interval, Interval>>);
static_assert(CanCallServer<ServerStreamPort<Interval, Interval>> && CanServeStream<ServerStreamPort<Interval, Interval>>);
static_assert(CanCallBidi<BidiStreamCaller<Interval, Interval>> && !CanServeStream<BidiStreamCaller<Interval, Interval>>);
static_assert(CanServeStream<BidiStreamCallee<Interval, Interval>> && !CanCallBidi<BidiStreamCallee<Interval, Interval>>);
static_assert(CanCallBidi<BidiStreamPort<Interval, Interval>> && CanServeStream<BidiStreamPort<Interval, Interval>>);

TEST(Ports, ATopicTravelsFromAPublisherToASubscriber) {
  Pair<> p;
  std::vector<Reading> got;
  std::vector<Rpc> acks;
  ASSERT_TRUE(p.Open());
  const TopicPublisher<Reading> pub({&p.b}, kTopic);
  const TopicPort<Reading> sub({&p.a}, kTopic);
  EXPECT_PORT(Ok, sub.Subscribe([&got](const Reading& r) { got.push_back(r); }));
  EXPECT_PORT(Ok, pub.Send(Reading{.centi_c = 7, .uptime_s = 1}, p.now));
  p.Settle();
  ASSERT_EQ(got.size(), 1U);
  EXPECT_EQ(got[0].centi_c, 7);
  const TopicPublisher<Reading> acked({&p.b}, kAcked);
  EXPECT_PORT(Ok, TopicSubscriber<Reading>({&p.a}, kAcked).Subscribe([](const Reading&) {}));
  EXPECT_PORT(Ok, acked.Send(Reading{}, p.now, [&acks](Rpc r) { acks.push_back(r); }));
  p.Settle();
  ASSERT_EQ(acks.size(), 1U);
  EXPECT_TRUE(acks[0] == Rpc::Ok);
}

TEST(Ports, AUnaryCallUsesTheDefaultDeadlineUnlessOneIsGiven) {
  Pair<> p;
  std::vector<Outcome<Interval>> out;
  ASSERT_TRUE(p.Open());
  const UnaryCaller<Interval, Interval> caller({&p.b}, kSet, kDeadline);
  EXPECT_PORT(Ok, UnaryCallee<Interval, Interval>({&p.a}, kSet).Serve([](const Interval&, Reply<Interval>) -> Status { return Status::Ok; }));  // never replies
  const auto done = [&out](const Outcome<Interval>& o) { out.push_back(o); };
  const Result<Call> first = caller.Call(Interval{1}, done, p.now);  // the callee never replies
  ASSERT_TRUE(first);
  p.Run(250);
  EXPECT_TRUE(out.empty());  // the default is 300 ms
  p.Run(100);
  ASSERT_EQ(out.size(), 1U);
  EXPECT_TRUE(out[0].status == Rpc::DeadlineExceeded);
  const Result<Call> second = caller.Call(Interval{2}, done, p.now, std::chrono::milliseconds(50));
  ASSERT_TRUE(second);
  p.Run(100);
  ASSERT_EQ(out.size(), 2U);  // the 50 ms of this call, not the default
  EXPECT_TRUE(out[1].status == Rpc::DeadlineExceeded);
}

TEST(Ports, AUnaryPortCallsAndServesInBothDirections) {
  Pair<> p;
  std::uint32_t ab = 0, ba = 0;
  ASSERT_TRUE(p.Open());
  const UnaryPort<Interval, Interval> a({&p.a}, kSet, kDeadline), b({&p.b}, kSet, kDeadline);
  const auto twice = [](const Interval& r, Reply<Interval> rep) -> Status { return rep.ok(Interval{r.ms * 2}) ? Status::Ok : Status::Busy; };
  EXPECT_PORT(Ok, a.Serve(twice));
  EXPECT_PORT(Ok, b.Serve(twice));
  // one after the other, so that the replies inside the handlers are never refused: at the same turn each own REQUEST is queued and reply.ok says WouldBlock (twoway_test.cc)
  const Result<Call> x = b.Call(Interval{4}, [&ab](const Outcome<Interval>& o) { ab = o.value.ms; }, p.now);
  ASSERT_TRUE(x);
  p.Settle();
  const Result<Call> y = a.Call(Interval{5}, [&ba](const Outcome<Interval>& o) { ba = o.value.ms; }, p.now);
  ASSERT_TRUE(y);
  p.Settle();
  EXPECT_EQ(ab, 8U);
  EXPECT_EQ(ba, 10U);
}

TEST(Ports, TheThreeStreamShapesWorkThroughTheirPorts) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair<Limits{.max_packet = 244, .mtu = 20, .channels = 4, .max_message = 256, .rx_slots = 2, .tx_slots = 4, .max_calls = 4, .handlers = 4}> p;
  std::uint32_t total = 0, sum = 0, counted = 0, echoed = 0;
  bool done[3]{};
  ASSERT_TRUE(p.Open());
  EXPECT_PORT(Ok, ClientStreamCallee<Interval, Interval>({&p.a}, kSum).Serve([&total](Incoming<Interval>& in, Reply<Interval> r) -> Status {
    if (in.step == Step::Item) {
      total += in.value->ms;
    }
    return in.step == Step::End ? r.ok(Interval{total}) : Status(Status::Ok);
  }));
  std::optional<StreamReply<Interval>> reply;  // the reply stream of the count, kept for the loop below
  std::uint32_t to_send = 0;
  EXPECT_PORT(Ok, ServerStreamCallee<Interval, Interval>({&p.a}, kCount).Serve([&reply, &to_send](Incoming<Interval>& in, StreamReply<Interval> out) -> Status {
    if (in.step == Step::Start) {
      reply = out, to_send = in.value->ms;
    }
    return Status::Ok;
  }));
  EXPECT_PORT(Ok, BidiStreamCallee<Interval, Interval>({&p.a}, kEcho).Serve([](Incoming<Interval>& in, StreamReply<Interval> out) -> Status {
    if (in.step == Step::Item) {
      return out.send(Interval{in.value->ms * 2});
    }
    return in.step == Step::End ? out.finish() : Status(Status::Ok);
  }));
  Result<RequestStreamCall<Interval>> c1 =
      ClientStreamCaller<Interval, Interval>({&p.b}, kSum, kDeadline).Call([&](const Outcome<Interval>& o) { sum = o.value.ms, done[0] = true; }, p.now);
  const Result<Call> c2 =
      ServerStreamPort<Interval, Interval>({&p.b}, kCount, kDeadline)
          .Call(Interval{2}, [&counted](Incoming<Interval>&) { ++counted; }, [&](Rpc) { done[1] = true; }, p.now, std::chrono::milliseconds(2000));
  Result<RequestStreamCall<Interval>> c3 =
      BidiStreamCaller<Interval, Interval>({&p.b}, kEcho, kDeadline)
          .Call([&echoed](Incoming<Interval>& in) { echoed += in.value->ms; }, [&](Rpc) { done[2] = true; }, p.now, std::chrono::milliseconds(2000));
  ASSERT_TRUE(c1 && c2 && c3);
  bool sent[2]{}, ended[2]{};  // an item waits for the REQUEST to be settled: WouldBlock, try again each millisecond
  for (int i = 0; i < 3000 && !(done[0] && done[1] && done[2]); ++i) {
    sent[0] = sent[0] || c1.value().send(Interval{5}, p.now).ok();
    sent[1] = sent[1] || c3.value().send(Interval{21}, p.now).ok();
    ended[0] = ended[0] || (sent[0] && c1.value().end(p.now).ok());
    ended[1] = ended[1] || (sent[1] && c3.value().end(p.now).ok());
    while (reply && to_send > 0 && reply->send(Interval{1}).ok()) {
      --to_send;  // WouldBlock: no credit yet
    }
    if (reply && to_send == 0 && reply->finish().ok()) {
      reply.reset();
    }
    p.Run(1);
  }
  EXPECT_TRUE(done[0] && done[1] && done[2]);
  EXPECT_EQ(sum, 5U);
  EXPECT_EQ(counted, 2U);
  EXPECT_EQ(echoed, 42U);
}

TEST(Ports, WithoutAStreamWindowTheStreamPortsAnswerUnsupported) {
  constexpr Limits kNone{
      .max_packet = 244, .mtu = 20, .channels = 4, .max_message = 256, .rx_slots = 2, .tx_slots = 2, .max_calls = 2, .handlers = 4, .stream_window = 0};
  Pair<kNone> p;
  ASSERT_TRUE(p.Open());
  EXPECT_PORT(Unsupported, ServerStreamCallee<Interval, Interval>({&p.a}, kCount).Serve(kNoStream));
  EXPECT_PORT(Unsupported, ServerStreamCaller<Interval, Interval>({&p.b}, kCount, kDeadline).Call(Interval{1}, kNoItems, kNoRpc, p.now).status());
  EXPECT_PORT(Ok, UnaryCallee<Interval, Interval>({&p.a}, kSet).Serve(kNoop));  // the other shapes are not touched
}

TEST(Ports, ABindingWhoseUseFailedAnswersWhyFromEveryOperation) {
  const Binding failed{nullptr, Status::InvalidArgument};  // the link is null: nothing may touch it
  EXPECT_PORT(InvalidArgument, TopicPublisher<Reading>(failed, kTopic).Send(Reading{}, 0));
  EXPECT_PORT(InvalidArgument, TopicSubscriber<Reading>(failed, kTopic).Subscribe([](const Reading&) {}));
  EXPECT_PORT(InvalidArgument, UnaryCaller<Interval, Interval>(failed, kSet, kDeadline).Call(Interval{}, kNoOutcome, 0).status());
  EXPECT_PORT(InvalidArgument, UnaryCallee<Interval, Interval>(failed, kSet).Serve(kNoop));
  EXPECT_PORT(InvalidArgument, ClientStreamCaller<Interval, Interval>(failed, kSum, kDeadline).Call(kNoOutcome, 0).status());
  EXPECT_PORT(InvalidArgument, BidiStreamCallee<Interval, Interval>(failed, kEcho).Serve(kNoStream));
  EXPECT_PORT(InvalidArgument, ServerStreamPort<Interval, Interval>(failed, kCount, kDeadline).Serve(kNoStream));
}

TEST(Ports, ADeadlineIsCutToWhatTheCoreTakes) {
  EXPECT_EQ(deadline_ms(std::chrono::milliseconds(-5)), 0U);
  EXPECT_EQ(deadline_ms(std::chrono::milliseconds(2000)), 2000U);
  EXPECT_EQ(deadline_ms(std::chrono::hours(24 * 365)), 0xFFFFFFFFU);
}

}  // namespace
}  // namespace tpp_test
