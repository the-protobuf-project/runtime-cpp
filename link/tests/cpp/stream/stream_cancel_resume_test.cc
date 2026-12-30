// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/stream/stream_cancel_resume_test.cc After a streaming call is
 * cancelled, what comes next goes through: the items of a new call, a unary call and a
 * publish on the same channel, within a few turns, whatever the cancel caught (spec.md
 * sections 6.7, 7.4, 7.7: a REQUEST in flight, an ITEM queued or in flight, no credit, an
 * END in flight). Two rules for the loop that drives it, which this file pins. (1) The
 * caller's loop pumps BOTH ends between a WouldBlock and the next try: the position of
 * the channel is freed by the peer's ACK of the item and of the CANCEL, so a loop that
 * pumps only its own link waits for ever, with or without a cancel; the clock may stand
 * still. (2) The callee's application drops what it kept (keep) of a call when its
 * handler is told Step::Ended or when it answers the call: consume of a call that is over
 * answers NotFound (spec.md 7.7 rule 2), and a count that still holds such an item makes
 * every consume of the next call InvalidArgument, so no grant goes out and the sender
 * waits at its window for ever. That count, not the link, was the stall of the run-time
 * test of the generated Push. Two links over the memory wire (the Connection of the
 * factories), window 2, one channel for all. @ingroup link_tests */
#include <cstdint>
#include <functional>
#include <optional>

#include "link/drivers/memory/memory.hpp"
#include "link/tests/cpp/rig/stream_rig.hpp"
#include "link/tests/cpp/rig/stream_cancel_resume_rig.hpp"

namespace tpp_test {
namespace {

TEST(StreamCancelResume, TheNextWorkGoesThroughWheneverTheCancelCaughtTheCall) {
  TPP_SKIP_WITHOUT_STREAMING();
  for (const At at :
       {At::Request, At::ItemQueued, At::ItemInFlight, At::NoCredit, At::EndInFlight}) {
    for (const Turns t : {Turns::Both, Turns::BothFrozen}) {
      for (const int lag : {0, 10}) {
        World w;
        ASSERT_TRUE(w.Start());
        CancelAt(w, at, lag);
        const Next n = RunNext(w, t);
        const int where = static_cast<int>(at) * 100 + static_cast<int>(t) * 10 + lag;
        EXPECT_TRUE(n.status == Rpc::Ok && n.sum == 21 && n.sent == 6) << where;
        EXPECT_TRUE(n.call > 0 && n.call < 100 && n.unary > 0 && n.unary < 20 &&
                    n.publish > 0 && n.publish < 20)
            << where;  // a few turns
      }
    }
  }
}

TEST(StreamCancelResume, AnUnpumpedPeerStopsTheCallerWithOrWithoutACancel) {
  TPP_SKIP_WITHOUT_STREAMING();
  for (const Turns t : {Turns::CallerAlone, Turns::CallerAloneFrozen}) {
    World w;
    ASSERT_TRUE(w.Start());
    CancelAt(w, At::ItemInFlight, 0);
    Next n = RunNext(w, t);
    EXPECT_TRUE(n.call == -1 &&
                n.sent == 0);  // the CANCEL cannot leave until the item is acknowledged,
                               // and the peer is not pumped: WouldBlock
    n = RunNext(w, Turns::Both);  // the same loop with the peer pumped goes through
    EXPECT_TRUE(n.status == Rpc::Ok && n.sum == 21);
    World fresh;  // the control: no cancel at all
    ASSERT_TRUE(fresh.Start());
    n = RunNext(fresh, t);
    EXPECT_TRUE(n.call == -1 && n.sent == 0);  // the REQUEST is never acknowledged, so
                                               // the first item is WouldBlock for ever
  }
}

TEST(StreamCancelResume, AKeptItemOfACancelledCallMustBeDroppedAtStepEnded) {
  TPP_SKIP_WITHOUT_STREAMING();
  World w;
  ASSERT_TRUE(w.Start());
  w.drop_at_ended =
      false;  // the application keeps counting the item of the call that was cancelled
  CancelAt(w, At::ItemInFlight, 10);
  const Next n = RunNext(w, Turns::Both);
  EXPECT_TRUE(
      n.call == -1 &&
      n.sent ==
          2);  // the window of 2 is full and no grant comes: WouldBlock for 200 turns
  ASSERT_GE(w.refused.size(), 2U);
  EXPECT_TRUE(w.refused.front() ==
              Status::NotFound);  // the item of the cancelled call, asked again every
                                  // turn until the new call's first item
  EXPECT_TRUE(w.refused.back() ==
              Status::InvalidArgument);  // then that item plus those of the new call:
                                         // more than the new call delivered
}

}  // namespace
}  // namespace tpp_test
