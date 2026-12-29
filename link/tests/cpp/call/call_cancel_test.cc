/** @file link/tests/cpp/call/call_cancel_test.cc Call::cancel and the handle: an explicit cancel (both overloads) runs the done callback with Cancelled, as in C; the destructor (and an assignment
 * over an open handle) cancels without running it, because what the callback captured may be gone; a handle destroyed after its call ended, a
 * moved-from handle, and detach. @ingroup link_tests */
#include <utility>

#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {
namespace {

constexpr Method<Interval, Interval> kSet{.id = 33, .channel = 2};

/// What the test saw.
struct Seen {
  std::vector<Outcome<Interval>> outcomes;  ///< Every end of a call.
  std::vector<Event> events;                ///< Every event.
  std::vector<Reply<Interval>> kept;        ///< Replies the handler kept for later.
};

/// Records an end of a call.
struct Hooks {
  Seen* s;  ///< The record.
  /// Records an end of a call.
  void operator()(const Outcome<Interval>& o) const { s->outcomes.push_back(o); }
};

TEST(Call, AnExplicitCancelRunsTheDoneCallbackWithCancelledAndTheCalleeIsTold) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.on_event([&s](const Event& e) { s.events.push_back(e); });
  p.a.serve(kSet, [](const Interval&, Reply<Interval>) -> Status { return Status::Ok; });
  Result<Call> c = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
  ASSERT_TRUE(c);
  p.Run(20);
  EXPECT_ST(c.value().cancel(p.now), Ok);
  ASSERT_EQ(s.outcomes.size(), 1U) << "as in C: on_result runs inside the cancel";
  EXPECT_TRUE(s.outcomes[0].status == Rpc::Cancelled);
  EXPECT_FALSE(c.value().pending());
  EXPECT_ST(c.value().cancel(p.now), NotFound);  // the second cancel finds nothing and runs nothing
  p.Run(20);
  EXPECT_EQ(s.outcomes.size(), 1U);
  bool cancelled = false;
  for (const Event& e : s.events) cancelled = cancelled || e.code == Ev::CallCancelled;
  EXPECT_TRUE(cancelled);
}

TEST(Call, TheCancelWithoutATimeRunsTheDoneCallbackToo) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.serve(kSet, [](const Interval&, Reply<Interval>) -> Status { return Status::Ok; });
  Result<Call> c = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
  ASSERT_TRUE(c);
  p.Run(20);
  EXPECT_ST(c.value().cancel(), Ok);
  ASSERT_EQ(s.outcomes.size(), 1U);
  EXPECT_TRUE(s.outcomes[0].status == Rpc::Cancelled);
  EXPECT_FALSE(c.value().pending());
  EXPECT_ST(c.value().cancel(), NotFound);
  EXPECT_EQ(s.outcomes.size(), 1U);
}

TEST(Call, TheDestructorCancelsWithoutRunningTheDoneCallback) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.on_event([&s](const Event& e) { s.events.push_back(e); });
  p.a.serve(kSet, [](const Interval&, Reply<Interval>) -> Status { return Status::Ok; });
  {
    const Result<Call> c = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
    ASSERT_TRUE(c);
    p.Run(20);
  }  // what Hooks points at may be gone when a handle goes out of scope: the callback must not run
  p.Run(20);
  EXPECT_TRUE(s.outcomes.empty());
  bool cancelled = false;
  for (const Event& e : s.events) cancelled = cancelled || e.code == Ev::CallCancelled;
  EXPECT_TRUE(cancelled) << "the callee is told all the same";
}

TEST(Call, ADestructorAfterTheDoneCallbackRanCancelsNothingAndLeavesTheEntryAlone) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.on_event([&s](const Event& e) { s.events.push_back(e); });
  p.a.serve(kSet, [&s](const Interval& req, Reply<Interval> reply) -> Status {
    if (req.ms == 7) {  // this one is answered later (never)
      s.kept.push_back(reply);
      return Status::Ok;
    }
    return reply.ok(req) ? Status::Ok : Status::Busy;
  });
  Result<Call> later = Status(Status::NotFound);
  {
    Result<Call> c = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
    ASSERT_TRUE(c);
    p.Settle();
    ASSERT_EQ(s.outcomes.size(), 1U);  // its done callback ran
    EXPECT_FALSE(c.value().pending());
    later = p.b.call(kSet, Interval{7}, 5000, Hooks{&s}, p.now);  // the entry of c may be reused
    ASSERT_TRUE(later);
    p.Run(20);
  }  // c is destroyed here: it must not cancel anything
  EXPECT_TRUE(later.value().pending());
  p.Run(20);
  EXPECT_EQ(s.outcomes.size(), 1U);
  for (const Event& e : s.events) EXPECT_FALSE(e.code == Ev::CallCancelled);
  EXPECT_ST(later.value().cancel(p.now), Ok);
  ASSERT_EQ(s.outcomes.size(), 2U);
  EXPECT_TRUE(s.outcomes[1].status == Rpc::Cancelled);
}

TEST(Call, AMovedFromHandleIsEmptyAndTheCallLivesOnInTheNewOne) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.on_event([&s](const Event& e) { s.events.push_back(e); });
  p.a.serve(kSet, [&s](const Interval&, Reply<Interval> reply) -> Status {
    s.kept.push_back(reply);
    return Status::Ok;
  });
  Call to;
  EXPECT_FALSE(to.pending());
  EXPECT_ST(to.cancel(), NotFound);  // an empty handle has nothing to cancel
  {
    Result<Call> from = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
    ASSERT_TRUE(from);
    const std::uint32_t id = from.value().id();
    to = std::move(from.value());
    EXPECT_FALSE(from.value().pending());
    EXPECT_ST(from.value().cancel(p.now), NotFound);
    EXPECT_ST(from.value().cancel(), NotFound);
    EXPECT_EQ(to.id(), id);
    EXPECT_TRUE(to.pending());
  }  // the moved-from handle is destroyed: the call is not cancelled
  p.Run(20);
  EXPECT_TRUE(to.pending());
  for (const Event& e : s.events) EXPECT_FALSE(e.code == Ev::CallCancelled);
  ASSERT_EQ(s.kept.size(), 1U);
  EXPECT_ST(s.kept[0].ok(Interval{5}), Ok);
  p.Settle();
  ASSERT_EQ(s.outcomes.size(), 1U);
  EXPECT_EQ(s.outcomes[0].value.ms, 5U);
  EXPECT_FALSE(to.pending());
}

TEST(Call, AssigningOverAnOpenHandleCancelsItLikeTheDestructor) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.serve(kSet, [](const Interval&, Reply<Interval>) -> Status { return Status::Ok; });
  Call target;
  {
    Result<Call> first = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
    ASSERT_TRUE(first);
    target = std::move(first.value());
  }
  p.Run(20);
  Call other;
  target = std::move(other);  // the open call of target ends; as in the destructor, its done callback does not run
  p.Run(20);
  EXPECT_FALSE(target.pending());
  EXPECT_TRUE(s.outcomes.empty());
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
    const Result<Call> scoped = p.b.call(kSet, Interval{1}, 5000, Hooks{&s}, p.now);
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

}  // namespace
}  // namespace tpp_test
