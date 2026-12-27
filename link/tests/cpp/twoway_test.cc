// Two calls in opposite directions on one channel, with the typed API, and a trace of every unit on the wire (a Port of rig.hpp, tapped).
#include <cstdio>
#include <string>

#include "rig.hpp"
#include "thermo_codec.hpp"

namespace tpp_test {
namespace {

constexpr Method<Interval, Interval> kAskB{.id = 33, .channel = 2};  ///< Served by B, called by A.
constexpr Method<Interval, Interval> kAskA{.id = 34, .channel = 2};  ///< Served by A, called by B: the same channel, the other direction.

/// A Port that writes each unit it sends to a log, as "A> hex" or "B> hex"; the link pumps it like any transport.
struct Tap {
  Port& p;                        ///< The port under it.
  char who;                       ///< The letter in the log.
  std::vector<std::string>* log;  ///< The log.
  Facts facts() const { return p.facts(); }
  Status send(std::span<const std::byte> u) {
    const Status s = p.send(u);
    if (s == Status::Ok) {
      std::string line(1, who);
      line += "> ";
      for (const std::byte b : u) line += "0123456789ABCDEF"[std::to_integer<int>(b) >> 4], line += "0123456789ABCDEF"[std::to_integer<int>(b) & 15];
      log->push_back(line);
    }
    return s;
  }
  Result<std::size_t> receive(std::span<std::byte> b) { return p.receive(b); }
  bool connected() const { return p.connected(); }
};

/// What a handler does when it is given a request.
enum class How {
  GiveUp,  ///< Replies inside the handler and returns Ok whatever the reply returned.
  Busy,    ///< Replies inside the handler and returns Busy when the reply says WouldBlock (what Reply::ok documents).
  Defer,   ///< Keeps the Reply and answers later, at the next turn.
};

/// One side: what its handler does, what it was asked and what its calls ended with.
struct Node {
  How how = How::Busy;                  ///< The handler's way.
  int asked = 0;                        ///< Requests handled.
  std::vector<Status> replied;          ///< What Reply::ok returned inside the handler, each time.
  std::vector<Reply<Interval>> kept;    ///< The replies kept by How::Defer.
  std::vector<Rpc> ended;               ///< The status of each call of this side that ended.
  /// The handler of a method.
  auto Handler() {
    return [this](const Interval& req, Reply<Interval> reply) -> Status {
      ++asked;
      if (how == How::Defer) return kept.push_back(reply), Status::Ok;
      const Status s = reply.ok(Interval{req.ms + 1});
      replied.push_back(s);
      return how == How::Busy && !s ? Status::Busy : Status::Ok;
    };
  }
};

/// The callback of a call: writes its end to the node.
struct Done {
  Node* n;  ///< The node.
  /// Records the status of the end.
  void operator()(const Outcome<Interval>& o) const { n->ended.push_back(o.status); }
};

/// Two links of rig.hpp with tapped ports, and the clock: both are stepped at each millisecond, A first.
struct World {
  Pair<> p;                       ///< The links and the wire.
  Node a, b;                      ///< The two sides.
  std::vector<std::string> trace; ///< Every unit sent, in order.
  Tap ta{p.pa, 'A', &trace}, tb{p.pb, 'B', &trace};  ///< The tapped ports.
  /// Both stepped once at the current time, until nothing moves.
  void Settle() {
    for (int quiet = 0, i = 0; quiet < 2 && i < 2000; ++i) {
      const std::size_t n = trace.size();
      p.a.pump(ta, p.now);
      p.b.pump(tb, p.now);
      quiet = n == trace.size() && p.wire.q[0].empty() && p.wire.q[1].empty() ? quiet + 1 : 0;
    }
  }
  /// Moves the clock ms milliseconds, settling at each.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; ++i, ++p.now) {
      if (a.how == How::Defer || b.how == How::Defer) Answer();
      Settle();
    }
  }
  /// The kept replies are answered (the next turn of a program that deferred them).
  void Answer() {
    for (Node* n : {&a, &b}) {
      std::vector<Reply<Interval>> again;  // a refused reply (WouldBlock) is asked again at the next turn
      for (const Reply<Interval>& r : n->kept) {
        if (r.ok(Interval{1}) == Status::WouldBlock) again.push_back(r);
      }
      n->kept = again;
    }
  }
  /// Opens the session and installs the handlers: A serves kAskA, B serves kAskB.
  bool Start() {
    if (!p.Open()) return false;
    (void)p.a.serve(kAskA, a.Handler());
    (void)p.b.serve(kAskB, b.Handler());
    trace.clear();
    return true;
  }
  /// Prints the trace (for the report of a run: bazel test --test_output=all).
  void Print(const char* title) const {
    std::printf("-- %s\n", title);
    for (const std::string& s : trace) std::printf("%s\n", s.c_str());
  }
};

TEST(TwoWay, ReplyInsideTheHandlerIsRefusedWhileTheOwnRequestIsQueued) {
  World w;
  w.a.how = w.b.how = How::GiveUp;
  ASSERT_TRUE(w.Start());
  auto ca = w.p.a.call(kAskB, Interval{1}, 500, Done{&w.a}, w.p.now);
  auto cb = w.p.b.call(kAskA, Interval{1}, 500, Done{&w.b}, w.p.now);  // the same turn
  ASSERT_TRUE(ca && cb);
  w.Run(5);
  w.Print("both call at the same turn, handlers reply inside and give up");
  ASSERT_EQ(w.a.replied.size(), 1U);
  ASSERT_EQ(w.b.replied.size(), 1U);
  EXPECT_ST(w.a.replied[0], WouldBlock);  // each side's own REQUEST sat in its slot, taken or not acknowledged yet (spec.md 6.7: the channel holds an acknowledged message)
  EXPECT_ST(w.b.replied[0], WouldBlock);
  EXPECT_TRUE(w.a.ended.empty() && w.b.ended.empty());  // the refused replies were never sent, and the handlers gave up
  w.Run(600);
  ASSERT_EQ(w.a.ended.size(), 1U);
  ASSERT_EQ(w.b.ended.size(), 1U);
  EXPECT_TRUE(w.a.ended[0] == Rpc::DeadlineExceeded);  // nothing came: each caller waited for its deadline
  EXPECT_TRUE(w.b.ended[0] == Rpc::DeadlineExceeded);
  EXPECT_EQ(w.a.asked + w.b.asked, 2);  // and nobody sent a request again: Ok was answered
}

TEST(TwoWay, BusyOnAWouldBlockReplyRepeatsInStepUntilTheDeadlines) {
  World w;
  w.a.how = w.b.how = How::Busy;
  ASSERT_TRUE(w.Start());
  auto ca = w.p.a.call(kAskB, Interval{1}, 500, Done{&w.a}, w.p.now);
  auto cb = w.p.b.call(kAskA, Interval{1}, 500, Done{&w.b}, w.p.now);
  ASSERT_TRUE(ca && cb);
  w.Run(600);
  w.Print("both call at the same turn, handlers reply inside and answer Busy to WouldBlock");
  ASSERT_EQ(w.a.ended.size(), 1U);
  ASSERT_EQ(w.b.ended.size(), 1U);
  EXPECT_TRUE(w.a.ended[0] == Rpc::DeadlineExceeded);
  EXPECT_TRUE(w.b.ended[0] == Rpc::DeadlineExceeded);
  EXPECT_GE(w.a.asked, 3);  // the REQUEST was sent again after 100 and 200 ms (spec.md 6.6) and each time met the other's resend
  EXPECT_GE(w.b.asked, 3);
  for (const Status& s : w.a.replied) EXPECT_ST(s, WouldBlock);
  for (const Status& s : w.b.replied) EXPECT_ST(s, WouldBlock);
}

TEST(TwoWay, ADeferredReplyGoesAsSoonAsTheChannelIsFree) {
  World w;
  w.a.how = w.b.how = How::Defer;
  ASSERT_TRUE(w.Start());
  auto ca = w.p.a.call(kAskB, Interval{1}, 500, Done{&w.a}, w.p.now);
  auto cb = w.p.b.call(kAskA, Interval{1}, 500, Done{&w.b}, w.p.now);
  ASSERT_TRUE(ca && cb);
  w.Run(5);
  w.Print("both call at the same turn, handlers keep the Reply and answer at the next turn");
  ASSERT_EQ(w.a.ended.size(), 1U);
  ASSERT_EQ(w.b.ended.size(), 1U);
  EXPECT_TRUE(w.a.ended[0] == Rpc::Ok);
  EXPECT_TRUE(w.b.ended[0] == Rpc::Ok);
  EXPECT_EQ(w.a.asked, 1);  // nobody was told Busy: no resend
  EXPECT_EQ(w.b.asked, 1);
}

TEST(TwoWay, CallsOneTurnApartOrOnTwoChannelsDoNotCollide) {
  World w;
  ASSERT_TRUE(w.Start());
  auto ca = w.p.a.call(kAskB, Interval{1}, 500, Done{&w.a}, w.p.now);
  w.Run(1);
  auto cb = w.p.b.call(kAskA, Interval{1}, 500, Done{&w.b}, w.p.now);
  ASSERT_TRUE(ca && cb);
  w.Run(5);
  ASSERT_EQ(w.a.ended.size(), 1U);
  ASSERT_EQ(w.b.ended.size(), 1U);
  EXPECT_TRUE(w.a.ended[0] == Rpc::Ok && w.b.ended[0] == Rpc::Ok);
  EXPECT_EQ(w.a.asked + w.b.asked, 2);  // no Busy, no resend
  constexpr Method<Interval, Interval> kOtherChannel{.id = 34, .channel = 3};
  World v;
  ASSERT_TRUE(v.p.Open());
  (void)v.p.a.serve(kOtherChannel, v.a.Handler());
  (void)v.p.b.serve(kAskB, v.b.Handler());
  auto da = v.p.a.call(kAskB, Interval{1}, 500, Done{&v.a}, v.p.now);
  auto db = v.p.b.call(kOtherChannel, Interval{1}, 500, Done{&v.b}, v.p.now);  // the same turn, another channel
  ASSERT_TRUE(da && db);
  v.Run(5);
  ASSERT_EQ(v.a.ended.size(), 1U);
  ASSERT_EQ(v.b.ended.size(), 1U);
  EXPECT_TRUE(v.a.ended[0] == Rpc::Ok && v.b.ended[0] == Rpc::Ok);
  EXPECT_EQ(v.a.asked + v.b.asked, 2);
}

}  // namespace
}  // namespace tpp_test
