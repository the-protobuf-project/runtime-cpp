// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/cpp/rig/stream_ready_rig.hpp The rig of the tests of "a sender is told when it can send again": a device whose reply stream is held back by a slow consumer, and a caller whose request stream is held
 * back by a device that keeps its items. Two links over the pair of rig.hpp. @ingroup link_tests */
#ifndef TPP_TESTS_CPP_STREAM_READY_RIG_HPP_
#define TPP_TESTS_CPP_STREAM_READY_RIG_HPP_

#include <optional>

#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {

/// A publish that nobody asked for: it makes its link refuse the second one, so that the link raises an Ev::CanSend that no stream send was refused for.
constexpr Topic<Interval> kNoise{.id = 35, .channel = 1, .acknowledged = true};

/// Makes link l raise Ev::CanSend with no stream send behind it, and lets it settle.
template <class L> void RaiseCanSend(Pair<>& p, L& l) {
  for (int i = 0; i < 4; ++i) {
    (void)l.publish(kNoise, Interval{1}, p.now);
  }
  p.Settle();
}

/// What the device of these tests keeps of the call it serves, and what it was told.
struct Device {
  std::optional<StreamReply<Interval>> out;  ///< Set at Step::Start, reset at Step::Ended.
  int ready = 0, ended = 0, refused = 0;     ///< Steps Ready and Ended seen; sends refused with WouldBlock.
  bool resend = false;                       ///< True: Step::Ready sends items until one is refused.
  std::uint32_t next = 1;                    ///< The next item to send.
  /// Sends item next until one is refused; true when it stopped for that.
  bool SendUntilRefused() {
    while (out && out->send(Interval{next}).ok()) {
      ++next;
    }
    return out && ++refused > 0;
  }
  /// The handler of the reply stream.
  Status Handle(Incoming<Interval>& in, StreamReply<Interval> r) {
    if (in.step == Step::Start) {
      out = r;
    }
    if (in.step == Step::Ended) {
      out.reset(), ++ended;
    }
    if (in.step == Step::Ready && ++ready > 0 && resend) {
      (void)SendUntilRefused();
    }
    return Status::Ok;
  }
};

/// A call of kCount whose items the caller holds: the device is refused when the window of 4 is used up, and the credit returns with consume.
struct SlowCall {
  Pair<> p;                             ///< The two links, open.
  Device d;                             ///< The device, link a.
  std::uint32_t id = 0;                 ///< The call id seen by the caller.
  std::uint32_t got = 0;                ///< Items the caller has been given.
  Result<Call> call{Status::NotFound};  ///< The caller's handle.
  /// Opens the link, serves kCount and starts the call; true when the device holds the right to answer.
  bool Start() {
    if (!p.Open()) {
      return false;
    }
    if (!p.a.serve(kCount, [this](Incoming<Interval>& in, StreamReply<Interval> r) { return d.Handle(in, r); })) {
      return false;
    }
    call = p.b.call(kCount, Interval{0}, 60000, [this](Incoming<Interval>& in) { id = in.call_id, ++got, in.keep(); }, [](Rpc) {}, p.now);
    p.Settle();
    return call && d.out.has_value();
  }
  /// Sends items, letting the link settle before each so that the channel's position is free, until one is refused (for want of credit); how many went.
  std::uint32_t SendUntilRefused() {
    std::uint32_t n = 0;
    for (; n < 10; ++n) {
      p.Settle();
      if (!d.out.value().send(Interval{d.next}).ok()) {
        break;
      }
      ++d.next;
    }
    return n;
  }
  /// The caller consumes n items, and the link settles.
  void Consume(std::uint32_t n) {
    EXPECT_ST(p.b.consume(Side::Caller, id, n, p.now), Ok);
    p.Settle();
  }
};

/// A call of kSum whose items the device holds: the caller is refused when the window of 4 is used up, and the credit returns with consume.
struct HeldItems {
  Pair<> p;                                                    ///< The two links, open; the device is a.
  std::uint32_t id = 0;                                        ///< The call id seen by the device.
  Result<RequestStreamCall<Interval>> call{Status::NotFound};  ///< The caller's handle (link b).
  /// Opens the link, serves kSum with items that are kept and starts the call.
  bool Start() {
    if (!p.Open()) {
      return false;
    }
    if (!p.a.serve(kSum, [this](Incoming<Interval>& in, Reply<Interval>) -> Status {
          id = in.call_id;
          if (in.step == Step::Item) {
            in.keep();  // taken, but not consumed
          }
          return Status::Ok;
        })) {
      return false;
    }
    call = p.b.call(kSum, 60000, [](const Outcome<Interval>&) {}, p.now);
    p.Settle();
    return static_cast<bool>(call);
  }
  /// Sends items until one is refused; how many went.
  std::uint32_t SendUntilRefused() {
    std::uint32_t n = 0;
    for (; n < 10; ++n) {
      p.Settle();
      if (!call.value().send(Interval{n + 1}, p.now)) {
        break;
      }
    }
    return n;
  }
};

}  // namespace tpp_test

#endif  // TPP_TESTS_CPP_STREAM_READY_RIG_HPP_
