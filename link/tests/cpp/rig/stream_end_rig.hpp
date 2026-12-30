// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/rig/stream_end_rig.hpp The rig of the tests of the end of a
 * streaming call: a served call of each shape (0 sum, 1 count, 2 echo) whose handler
 * writes down every step, a caller of each shape that writes down how its call ended, and
 * the ways a call can end. @ingroup link_tests */
#ifndef TPP_TESTS_CPP_STREAM_END_RIG_HPP_
#define TPP_TESTS_CPP_STREAM_END_RIG_HPP_

#include <algorithm>
#include <cstdint>
#include <optional>
#include <type_traits>

#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {

/// What the handler does with a call: nothing (the call stays open), an answer with Ok,
/// or an answer with a status.
enum class Mode : std::uint8_t {
  Hold,
  Finish,
  Fail
};

/// How a call can end without the handler's answer.
enum class Cause : std::uint8_t {
  Cancelled,
  Deadline,
  Lost,
  Closed,
  Down
};

/// What the handler of a served call saw and kept.
struct Log {
  std::vector<Step> steps;               ///< Every step, in order.
  std::vector<Rpc> ended;                ///< The status of every Step::Ended.
  std::vector<std::uint32_t> ended_ids;  ///< The call of every Step::Ended.
  /// The right to answer a call with a reply stream, kept from Step::Start.
  std::optional<StreamReply<Interval>> sr;
  /// The right to answer a call with one reply, kept from Step::Start.
  std::optional<Reply<Interval>> rp;
  /// What it does to answer: at Step::End for one reply, at Step::Start for a reply
  /// stream.
  Mode mode = Mode::Hold;
  Rpc status = Rpc::FailedPrecondition;  ///< The status of Mode::Fail.
  /// A call is open for it; its answer was accepted.
  bool active = false, answered = false;
  /// How many steps of this kind.
  int Count(Step s) const {
    return static_cast<int>(std::count(steps.begin(), steps.end(), s));
  }
};

/// The handler of every shape: writes the step down, answers as the mode says, and frees
/// "active" at Step::Ended.
template <class Out> Status HandleStep(Log& g, Incoming<Interval>& in, Out out) {
  g.steps.push_back(in.step);
  if (in.step == Step::Start) {
    g.active = true;
  }
  if (in.step == Step::Ended) {
    g.ended.push_back(in.status), g.ended_ids.push_back(in.call_id), g.active = false;
    return Status::Ok;
  }
  const auto answer = [&g](auto& o) {
    if constexpr (std::is_same_v<Out, Reply<Interval>>) {
      g.answered = (g.mode == Mode::Finish ? o.ok(Interval{7}) : o.fail(g.status)).ok();
    } else {
      g.answered = (g.mode == Mode::Finish ? o.finish() : o.fail(g.status)).ok();
    }
  };
  if constexpr (std::is_same_v<Out, Reply<Interval>>) {
    if (in.step == Step::Start) {
      g.rp = out;
    }
    if (in.step == Step::End && g.mode != Mode::Hold) {
      answer(out);
    }
  } else if (in.step == Step::Start) {
    g.sr = out;
    if (g.mode != Mode::Hold) {
      answer(out);
    }
  }
  return Status::Ok;
}

/// Serves shape on link a with a handler that writes into g.
inline Status ServeShape(Pair<>& p, int shape, Log& g) {
  const auto h = [&g](Incoming<Interval>& in, auto out) -> Status {
    return HandleStep(g, in, out);
  };
  return shape == 0   ? p.a.serve(kSum, h)
         : shape == 1 ? p.a.serve(kCount, h)
                      : p.a.serve(kEcho, h);
}

/// The call of the caller of a shape and how it ended: every result its done handler was
/// given.
struct Caller {
  std::optional<Call> c;                          ///< The handle of a reply stream.
  std::optional<RequestStreamCall<Interval>> rc;  ///< The handle of the other two.
  /// The status of every run of the done handler.
  std::vector<Rpc> done;
  int items = 0;  ///< Reply items that arrived.
  /// The call, whatever its shape.
  Call& call() {
    return rc ? static_cast<Call&>(rc.value()) : c.value();
  }
};

/// Starts a call of shape from link b with this deadline (ms); the result goes to k.
inline Status BeginShape(Pair<>& p, int shape, Caller& k, std::uint32_t deadline) {
  const auto rpc = [&k](Rpc r) { k.done.push_back(r); };
  const auto item = [&k](Incoming<Interval>&) { ++k.items; };
  if (shape == 0) {
    auto r = p.b.call(
        kSum, deadline, [&k](const Outcome<Interval>& o) { k.done.push_back(o.status); },
        p.now);
    if (r) {
      k.rc.emplace(std::move(r.value()));
    }
    return r.status();
  }
  if (shape == 1) {
    auto r = p.b.call(kCount, Interval{0}, deadline, item, rpc, p.now);
    if (r) {
      k.c.emplace(std::move(r.value()));
    }
    return r.status();
  }
  auto r = p.b.call(kEcho, deadline, item, rpc, p.now);
  if (r) {
    k.rc.emplace(std::move(r.value()));
  }
  return r.status();
}

/**
 * Ends the call by cause and lets the links settle: a cancel from the caller, time (the
 * deadline), a session lost by a restart of the other end, or a close or down of this
 * one. at_callee says which end is the one whose handler is watched: a (the callee) or b
 * (the caller).
 */
inline void EndBy(Pair<>& p, Cause c, Caller& k, bool at_callee) {
  switch (c) {
    case Cause::Cancelled:
      (void)k.call().cancel(p.now), p.Settle();
      break;
    case Cause::Deadline:
      p.Run(400);
      break;
    case Cause::Lost: {
      Port& other = at_callee ? p.pb : p.pa;
      other.up = false, p.Run(1), other.up = true;
      RunUntil(p,
               [&] { return p.a.state() == State::Open && p.b.state() == State::Open; });
      break;
    }
    case Cause::Closed:
      (void)(at_callee ? p.a.close(0, p.now) : p.b.close(0, p.now)), p.Settle();
      break;
    case Cause::Down:
      (void)(at_callee ? p.a.down(p.now) : p.b.down(p.now)), p.Settle();
      break;
  }
}

}  // namespace tpp_test

#endif  // TPP_TESTS_CPP_STREAM_END_RIG_HPP_
