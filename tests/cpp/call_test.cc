// Typed calls: a reply through the codecs, a deadline, a cancel (by hand and by the destructor), a call that is not served.
#include "rig.hpp"
#include "thermo_codec.hpp"

namespace tpp_test {
namespace {

constexpr Method<Interval, Interval> kSet{.id = 33, .channel = 2};

/// What the test saw.
struct Seen {
  std::vector<Outcome<Interval>> outcomes;  ///< Every end of a call.
  std::vector<Event> events;                ///< Every event.
  int served = 0;                           ///< Handler calls.
  std::vector<Reply<Interval>> kept;        ///< Replies the handler kept for later.
};

/// Fills s.events and s.outcomes.
struct Hooks {
  Seen* s;  ///< The record.
  /// Records an end of a call.
  void operator()(const Outcome<Interval>& o) const { s->outcomes.push_back(o); }
};

TEST(Call, TheReplyArrivesThroughTheCodecs) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.serve(kSet, [&s](const Interval& req, Reply<Interval> reply) -> Status {
    ++s.served;
    return reply.ok(Interval{req.ms * 2}) ? Status::Ok : Status::Busy;
  });
  Result<Call> c = p.b.call(kSet, Interval{1500}, 500, Hooks{&s}, p.now);
  ASSERT_TRUE(c);
  EXPECT_TRUE(c.value().pending());
  p.Settle();
  ASSERT_EQ(s.outcomes.size(), 1U);
  EXPECT_TRUE(s.outcomes[0].ok());
  EXPECT_EQ(s.outcomes[0].value.ms, 3000U);
  EXPECT_EQ(s.served, 1);
  EXPECT_FALSE(c.value().pending());
  EXPECT_ST(c.value().cancel(), NotFound);  // nothing left to cancel
}

TEST(Call, AReplyCanBeKeptAndSentLater) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.serve(kSet, [&s](const Interval&, Reply<Interval> reply) -> Status {
    s.kept.push_back(reply);
    return Status::Ok;
  });
  Result<Call> c = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
  ASSERT_TRUE(c);
  p.Run(20);
  EXPECT_TRUE(s.outcomes.empty());
  ASSERT_EQ(s.kept.size(), 1U);
  EXPECT_ST(s.kept[0].ok(Interval{42}), Ok);
  p.Settle();
  ASSERT_EQ(s.outcomes.size(), 1U);
  EXPECT_EQ(s.outcomes[0].value.ms, 42U);
  EXPECT_ST(s.kept[0].ok(Interval{43}), NotFound);  // one answer per call
}

TEST(Call, AFailureStatusIsTheOutcome) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.serve(kSet, [](const Interval&, Reply<Interval> reply) -> Status {
    (void)reply.fail(Rpc::FailedPrecondition);
    return Status::Ok;
  });
  Result<Call> c = p.b.call(kSet, Interval{1}, 500, Hooks{&s}, p.now);
  p.Settle();
  ASSERT_EQ(s.outcomes.size(), 1U);
  EXPECT_TRUE(s.outcomes[0].status == Rpc::FailedPrecondition);
}

TEST(Call, TheDeadlinePassesAndTheCalleeIsTold) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.on_event([&s](const Event& e) { s.events.push_back(e); });
  p.a.serve(kSet, [](const Interval&, Reply<Interval>) -> Status { return Status::Ok; });  // never answers
  Result<Call> c = p.b.call(kSet, Interval{1}, 100, Hooks{&s}, p.now);
  ASSERT_TRUE(c);
  p.Run(50);
  EXPECT_TRUE(s.outcomes.empty());
  p.Run(100);
  ASSERT_EQ(s.outcomes.size(), 1U);
  EXPECT_TRUE(s.outcomes[0].status == Rpc::DeadlineExceeded);
  bool expired = false;
  for (const Event& e : s.events) expired = expired || e.code == Ev::CallExpired;
  EXPECT_TRUE(expired);
}

TEST(Call, CancelEndsTheCallWithoutTheCallbackAndTheCalleeIsTold) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.on_event([&s](const Event& e) { s.events.push_back(e); });
  p.a.serve(kSet, [](const Interval&, Reply<Interval>) -> Status { return Status::Ok; });
  Result<Call> c = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
  ASSERT_TRUE(c);
  p.Run(20);
  EXPECT_ST(c.value().cancel(p.now), Ok);
  EXPECT_FALSE(c.value().pending());
  p.Run(20);
  EXPECT_TRUE(s.outcomes.empty());
  bool cancelled = false;
  for (const Event& e : s.events) cancelled = cancelled || e.code == Ev::CallCancelled;
  EXPECT_TRUE(cancelled);
}

TEST(Call, TheDestructorCancelsAndDetachKeepsTheCall) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.on_event([&s](const Event& e) { s.events.push_back(e); });
  p.a.serve(kSet, [&s](const Interval&, Reply<Interval> reply) -> Status {
    s.kept.push_back(reply);
    return Status::Ok;
  });
  {
    Result<Call> scoped = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
    ASSERT_TRUE(scoped);
    p.Run(20);
  }  // cancelled here
  p.Run(20);
  bool cancelled = false;
  for (const Event& e : s.events) cancelled = cancelled || e.code == Ev::CallCancelled;
  EXPECT_TRUE(cancelled);
  EXPECT_TRUE(s.outcomes.empty());
  Result<Call> kept = p.b.call(kSet, Interval{2}, 5000, Hooks{&s}, p.now);
  ASSERT_TRUE(kept);
  kept.value().detach();
  p.Run(20);
  ASSERT_EQ(s.kept.size(), 2U);
  EXPECT_ST(s.kept[1].ok(Interval{9}), Ok);
  p.Settle();
  ASSERT_EQ(s.outcomes.size(), 1U);
  EXPECT_EQ(s.outcomes[0].value.ms, 9U);
}

TEST(Call, ACallNobodyServesIsUnimplementedAndAReplyThatDoesNotDecodeIsInternal) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  Result<Call> c = p.b.call(kSet, Interval{1}, 500, Hooks{&s}, p.now);
  p.Settle();
  ASSERT_EQ(s.outcomes.size(), 1U);
  EXPECT_TRUE(s.outcomes[0].status == Rpc::Unimplemented);
  constexpr Method<Interval, Blob> odd{.id = 34, .channel = 1};
  constexpr Method<Interval, Reading> expects{.id = 34, .channel = 1};
  p.a.serve(odd, [](const Interval&, Reply<Blob> reply) -> Status {
    Blob b;
    b.n = 2;  // not a Reading
    return reply.ok(b) ? Status::Ok : Status::Busy;
  });
  std::vector<Rpc> got;
  Result<Call> d = p.b.call(expects, Interval{1}, 500, [&got](const Outcome<Reading>& o) { got.push_back(o.status); }, p.now);
  ASSERT_TRUE(d);
  p.Settle();
  ASSERT_EQ(got.size(), 1U);
  EXPECT_TRUE(got[0] == Rpc::Internal);
}

TEST(Call, TheTableOfCallsIsFull) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  constexpr Method<Interval, Interval> m1{.id = 32, .channel = 1};
  p.a.serve(m1, [](const Interval&, Reply<Interval>) -> Status { return Status::Ok; });
  p.a.serve(kSet, [](const Interval&, Reply<Interval>) -> Status { return Status::Ok; });
  Result<Call> c1 = p.b.call(m1, Interval{1}, 5000, Hooks{&s}, p.now);
  Result<Call> c2 = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
  ASSERT_TRUE(c1 && c2);
  Result<Call> c3 = p.b.call(m1, Interval{1}, 5000, Hooks{&s}, p.now);  // channel 1 holds an acknowledged message in flight
  EXPECT_FALSE(c3);
  EXPECT_ST(c3.status(), WouldBlock);
  p.Settle();
  Result<Call> c4 = p.b.call(m1, Interval{1}, 5000, Hooks{&s}, p.now);  // nothing in flight, but both table entries are open
  EXPECT_ST(c4.status(), WouldBlock);
  EXPECT_ST(c1.value().cancel(p.now), Ok);
  p.Settle();
  Result<Call> c5 = p.b.call(m1, Interval{1}, 5000, Hooks{&s}, p.now);  // an entry is free again
  EXPECT_TRUE(c5);
}

}  // namespace
}  // namespace tpp_test
