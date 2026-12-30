// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/cpp/rig/twoway_rig.hpp The rig of the tests of calls in both directions on one channel: two links of rig.hpp with tapped ports (every unit sent is written to a log), a handler
 * with a way of answering, and a clock that steps both links at each millisecond. Used by twoway_test.cc and park_test.cc. @ingroup link_tests */
#ifndef TPP_TESTS_CPP_TWOWAY_RIG_HPP_
#define TPP_TESTS_CPP_TWOWAY_RIG_HPP_

#include <cstdint>
#include <cstdio>
#include <string>

#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {

/// Served by B, called by A.
inline constexpr Method<Interval, Interval> kAskB{.id = 33, .channel = 2};
/// Served by A, called by B: the same channel, the other direction.
inline constexpr Method<Interval, Interval> kAskA{.id = 34, .channel = 2};

/// A Port that writes each unit it sends to a log, as "A> hex" or "B> hex"; the link pumps it like any transport. It can lose units: skip lets that many through, then
/// lose swallows that many (the port says Ok and nothing arrives).
struct Tap {
  Port& p;                        ///< The port under it.
  char who;                       ///< The letter in the log.
  std::vector<std::string>* log;  ///< The log.
  int skip = 0, lose = 0;         ///< Units to let through before losing, and units to lose.
  /// The facts of the port under it.
  Facts facts() const {
    return p.facts();
  }
  /// Sends the unit and logs it, or loses it (skip, lose); the refusal of the port is passed on.
  Status send(std::span<const std::byte> u) {
    if (skip == 0 && lose > 0) {
      return --lose, log->push_back(std::string(1, who) + "> lost"), Status::Ok;
    }
    const Status s = p.send(u);
    if (s == Status::Ok) {
      if (skip > 0) {
        --skip;
      }
      std::string line(1, who);
      line += "> ";
      for (const std::byte b : u) {
        line += "0123456789ABCDEF"[std::to_integer<int>(b) >> 4], line += "0123456789ABCDEF"[std::to_integer<int>(b) & 15];
      }
      log->push_back(line);
    }
    return s;
  }
  /// The next unit that arrived, from the port under it.
  Result<std::size_t> receive(std::span<std::byte> b) {
    return p.receive(b);
  }
  /// Whether the port under it is up.
  bool connected() const {
    return p.connected();
  }
};

/// What a handler does when it is given a request.
enum class How : std::uint8_t {
  GiveUp,  ///< Replies inside the handler and returns Ok whatever the reply returned.
  Busy,    ///< Replies inside the handler and returns Busy when the reply says WouldBlock (what Reply::ok documents).
  Defer,   ///< Keeps the Reply and answers later, at the next turn.
  Refuse,  ///< Replies inside the handler and returns Busy whatever the reply returned: it refuses the request after it answered it.
  Hold,    ///< Returns Ok and does nothing else: the call stays open, nothing is kept and nothing is answered.
};

/// One side: what its handler does, what it was asked and what its calls ended with.
struct Node {
  How how = How::Busy;                ///< The handler's way.
  int asked = 0;                      ///< Requests handled.
  std::vector<Status> replied;        ///< What Reply::ok returned inside the handler, each time.
  std::vector<Reply<Interval>> kept;  ///< The replies kept by How::Defer.
  std::vector<Rpc> ended;             ///< The status of each call of this side that ended.
  std::vector<std::uint32_t> values;  ///< The reply of each call of this side that ended Ok, in the order the replies arrived.
  /// The handler of a method: the reply carries the request plus one.
  auto Handler() {
    return [this](const Interval& req, Reply<Interval> reply) -> Status {
      ++asked;
      if (how == How::Hold) {
        return Status::Ok;
      }
      if (how == How::Defer) {
        return kept.push_back(reply), Status::Ok;
      }
      const Status s = reply.ok(Interval{req.ms + 1});
      replied.push_back(s);
      return (how == How::Busy && !s) || how == How::Refuse ? Status::Busy : Status::Ok;
    };
  }
};

/// The callback of a call: writes its end to the node.
struct Done {
  Node* n;  ///< The node.
  /// Records the status of the end, and the value of a reply.
  void operator()(const Outcome<Interval>& o) const {
    n->ended.push_back(o.status);
    if (o.ok()) {
      n->values.push_back(o.value.ms);
    }
  }
};

/// Two links of rig.hpp with tapped ports, and the clock: both are stepped at each millisecond, A first. L are the limits of both.
template <Limits L = kLimits> struct World {
  Pair<L> p;                                         ///< The links and the wire.
  Node a, b;                                         ///< The two sides.
  std::vector<std::string> trace;                    ///< Every unit sent, in order.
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
      if (a.how == How::Defer || b.how == How::Defer) {
        Answer();
      }
      Settle();
    }
  }
  /// The kept replies are answered (the next turn of a program that deferred them).
  void Answer() {
    for (Node* n : {&a, &b}) {
      std::vector<Reply<Interval>> again;  // a refused reply (WouldBlock) is asked again at the next turn
      for (const Reply<Interval>& r : n->kept) {
        if (r.ok(Interval{1}) == Status::WouldBlock) {
          again.push_back(r);
        }
      }
      n->kept = again;
    }
  }
  /// Opens the session and installs the handlers: A serves kAskA, B serves kAskB.
  bool Start() {
    if (!p.Open()) {
      return false;
    }
    (void)p.a.serve(kAskA, a.Handler());
    (void)p.b.serve(kAskB, b.Handler());
    trace.clear();
    return true;
  }
  /// Prints the trace (for the report of a run: bazel test --test_output=all).
  void Print(const char* title) const {
    std::printf("-- %s\n", title);
    for (const std::string& s : trace) {
      std::printf("%s\n", s.c_str());
    }
  }
};

/// Two served calls on one channel, and the channel's position held at A for a long time: B loses its acknowledgement of A's own REQUEST (its first unit), so A's
/// REQUEST waits for its retransmission. The handler of A replies inside to the two calls of B, which are issued one turn apart.
template <Limits L> struct Held {
  World<L> w;                                                      ///< The links.
  Result<Call> ca = Status::Io, c1 = Status::Io, c2 = Status::Io;  ///< The call of A, and the two calls of B.
  /// Opens the session, loses B's ACK of A's REQUEST and issues the calls (settled at their turns): that of A, then those of B, which ask 10 and 20; calls is 1 or 2.
  bool Start(How how, int calls = 2, std::uint32_t deadline = 6000) {
    w.a.how = how, w.b.how = How::Hold;  // B takes the REQUEST of A and never answers it
    if (!w.Start()) {
      return false;
    }
    w.tb.lose = 1;
    ca = w.p.a.call(kAskB, Interval{1}, deadline, Done{&w.a}, w.p.now);
    w.Settle();
    c1 = w.p.b.call(kAskA, Interval{10}, deadline, Done{&w.b}, w.p.now);
    w.Settle(), ++w.p.now;
    if (calls > 1) {
      c2 = w.p.b.call(kAskA, Interval{20}, deadline, Done{&w.b}, w.p.now);
    }
    w.Settle();
    return ca && c1 && (calls < 2 || c2);
  }
};

}  // namespace tpp_test

#endif  // TPP_TESTS_CPP_TWOWAY_RIG_HPP_
