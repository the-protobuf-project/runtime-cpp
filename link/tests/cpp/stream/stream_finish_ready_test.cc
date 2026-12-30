// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/cpp/stream/stream_finish_ready_test.cc A finish() or fail() that the core refuses while no entry is free for it (Limits::parked) keeps nothing, so the handler of the reply stream is told by Step::Ready when it can try again,
 * as it is after a refused send. Without it a handler that ends its call from Start and Ready waits for the deadline of the call. A finish that is kept is not followed by Ready.
 * The scene: A (the device) serves a unary method and a reply stream. B calls the unary method; B's acknowledgement of A's reply is lost, so A's reply holds the channel and a transmit slot
 * until it is sent again. B calls the unary method again: A's second reply is refused and kept (the only entry). B calls the stream: A sends an item, and its finish is refused. @ingroup link_tests */
#include <optional>

#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {
namespace {

/// The limits of the rig with room for three served calls at once (two replies in flight and the stream), and the same with no entry for kept replies.
constexpr Limits kRoomy = [] {
  Limits l = kLimits;
  l.max_calls = 4;
  return l;
}();
constexpr Limits kRoomyNoPark = [] {
  Limits l = kRoomy;
  l.parked = 0;
  return l;
}();

/// A unary method on channel 1, the first served by A.
constexpr Method<Interval, Interval> kUnary{.id = 32, .channel = 1};
/// A reply stream on channel 3: the call whose end is refused.
constexpr ReplyStreamMethod<Interval, Interval> kStream{.id = 34, .channel = 3};

/// A (the device) with a unary handler that replies inside itself, and a stream handler that sends one item and ends the call from Start and from Ready.
template <Limits L = kRoomy> struct Scene {
  Pair<L> p;                                                                      ///< The two links, open; A serves, B calls.
  std::optional<StreamReply<Interval>> out;                                       ///< The right to answer the stream call.
  std::vector<Status> ends;                                                       ///< What finish() or fail() answered, each time.
  int ready = 0, items = 0, unary_done = 0;                                       ///< Steps Ready seen; items B took; unary calls of B that ended Ok.
  bool done = false;                                                              ///< The stream call of B ended.
  Rpc status = Rpc::Unavailable;                                                  ///< How it ended.
  bool use_fail = false;                                                          ///< True: the handler ends the call with fail(Internal) instead of finish().
  Result<Call> c1{Status::NotFound}, c2{Status::NotFound}, cs{Status::NotFound};  ///< The calls of B.
  /// Ends the call, and says what the layer answered.
  void End() {
    ends.push_back(use_fail ? out.value().fail(Rpc::Internal) : out.value().finish());
  }
  /// The handlers; true when both were served.
  bool Serve() {
    const Status u = p.a.serve(kUnary, [](const Interval& req, Reply<Interval> r) { return r.ok(Interval{req.ms}); });
    const Status s = p.a.serve(kStream, [this](Incoming<Interval>& in, StreamReply<Interval> r) {
      if (in.step == Step::Start) {
        out = r, ++items, (void)r.send(Interval{1}), End();
      }
      if (in.step == Step::Ready && ++ready > 0 && !ends.empty() && ends.back() == Status::WouldBlock) {
        End();  // owed: asked again when told
      }
      return Status::Ok;
    });
    return u.ok() && s.ok();
  }
  /// One call of the unary method by B, queued at the current time.
  Result<Call> Unary() {
    return p.b.call(kUnary, Interval{1}, 6000, [this](const Outcome<Interval>& o) { unary_done += o.ok() ? 1 : 0; }, p.now);
  }
  /// Opens, serves, and leads A to the state above up to the call of the stream: the first reply, whose acknowledgement is lost, and when two_replies is true the second one, kept.
  bool Prepare(bool two_replies) {
    if (!p.Open() || !Serve()) {
      return false;
    }
    c1 = Unary();
    p.Step();
    p.pb.drop_all = true;  // B's acknowledgement of A's reply is lost
    p.Step();
    p.pb.drop_all = false;
    if (two_replies) {
      c2 = Unary(), p.Step(), p.Step();
    }
    return c1 && (!two_replies || c2) && p.a.parked_replies() == (two_replies ? 1U : 0U);
  }
  /// Calls the stream and moves the clock until it ends or ms have passed.
  void Stream(std::uint32_t ms) {
    cs = p.b.call(kStream, Interval{1}, 6000, [this](Incoming<Interval>&) { ++items; }, [this](Rpc s) { done = true, status = s; }, p.now);
    for (std::uint32_t i = 0; i < ms && !done; ++i) {
      p.Run(1);
    }
  }
};

TEST(StreamFinishReady, ARefusedFinishIsFollowedByReadyAndTheCallEnds) {
  TPP_SKIP_WITHOUT_STREAMING();
  for (const bool fail : {false, true}) {
    Scene<> t;
    t.use_fail = fail;
    ASSERT_TRUE(t.Prepare(true));
    t.Stream(
        2000);  // the end of the stream is refused at Start (the entry is taken, the slots are in use) and goes at the next Ev::CanSend, a millisecond later
    ASSERT_GE(t.ends.size(), 2U);
    EXPECT_ST(t.ends[0], WouldBlock);  // the entry is taken by the second reply: nothing was kept
    EXPECT_ST(t.ends.back(), Ok);
    EXPECT_GE(t.ready, 1);
    EXPECT_TRUE(t.done);
    EXPECT_TRUE(t.status == (fail ? Rpc::Internal : Rpc::Ok));
    t.p.Run(3000);  // the second reply goes behind the first, when B has acknowledged the first one (A sends it again after about 2 s)
    EXPECT_EQ(t.unary_done, 2);
    EXPECT_EQ(t.p.a.parked_replies(), 0U);
  }
}

TEST(StreamFinishReady, AFinishThatIsKeptIsNotFollowedByReady) {
  TPP_SKIP_WITHOUT_STREAMING();
  Scene<> t;
  ASSERT_TRUE(t.Prepare(false));  // the entry is free
  t.Stream(2000);
  ASSERT_EQ(t.ends.size(), 1U);
  EXPECT_ST(t.ends[0], Ok);  // kept: sent when the slot is free
  EXPECT_EQ(t.ready, 0);
  EXPECT_TRUE(t.done);
  EXPECT_TRUE(t.status == Rpc::Ok);
}

TEST(StreamFinishReady, WithNoEntryAtAllARefusedFinishIsFollowedByReadyToo) {
  TPP_SKIP_WITHOUT_STREAMING();
  Scene<kRoomyNoPark> t;  // Limits::parked = 0: every finish that the core refuses reaches the handler
  ASSERT_TRUE(t.Prepare(false));
  t.Stream(2000);
  ASSERT_GE(t.ends.size(), 2U);
  EXPECT_ST(t.ends[0], WouldBlock);
  EXPECT_ST(t.ends.back(), Ok);
  EXPECT_GE(t.ready, 1);
  EXPECT_TRUE(t.done);
  EXPECT_TRUE(t.status == Rpc::Ok);
}

}  // namespace
}  // namespace tpp_test
