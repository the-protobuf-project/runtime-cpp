// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/rt/rt_queue.cc The command queue of the real-time peer:
 * its lanes, what it gives the link and what a close ends; see rt_peer.h and
 * docs/interop.md section 6. @ingroup link_tests */
#include <algorithm>

#include "link/tests/interop/peer/rt/rt_peer.h"

namespace tpp_interop {
namespace {
/// The queue of a command: its channel (at most 6), 0 for a ping, 7 for a cancel or a
/// reply.
std::size_t LaneOf(const Waiting& w) {
  if (w.op == Op::kPing) {
    return 0;
  }
  return w.op == Op::kPublish || w.op == Op::kCall ? std::min<std::size_t>(w.chan, 6U)
                                                   : 7U;
}
}  // namespace

/// Ends a command left waiting at a close: a call with UNAVAILABLE, a ping or an
/// acknowledged publish done with 14, a best-effort publish refused.
void RtPeer::EndClosed(const Waiting& w) const {
  const std::string tag = std::to_string(w.tag);
  if (w.op == Op::kCall) {
    Print("result " + tag + " 14 -");  // UNAVAILABLE, as the open results of the close
  } else if (w.op == Op::kPing || (w.op == Op::kPublish && w.ack)) {
    Print("done " + tag + " 14");
  } else if (w.op == Op::kPublish) {
    Print("refused " + tag + " " +
          std::to_string(
              TPP_LINK_E_NOT_OPEN));  // a best-effort publish has no status ending
  }
}

/// Queues w in its lane (or ends it when the session is closed) and gives the link what
/// it can take.
void RtPeer::Add(Waiting w) {
  if (closed_) {
    return EndClosed(w);
  }
  lane_[LaneOf(w)].push_back(std::move(w));
  Drain();
}

/// True when a command with tag waits in one of the lanes 0..6.
bool RtPeer::Queued(std::uint32_t tag) const {
  for (std::size_t i = 0; i < 7U; ++i) {
    if (std::any_of(lane_[i].begin(), lane_[i].end(),
                    [tag](const Waiting& w) { return w.tag == tag; })) {
      return true;
    }
  }
  return false;
}

/// Gives w to the link. @return false when it has to wait (the link would block, is not
/// open, or a cancel's call is still queued)
bool RtPeer::Take(const Waiting& w) {
  std::int32_t rc = TPP_LINK_OK;
  switch (w.op) {
    case Op::kPublish:
      rc = link_.Publish(now_, w.chan, w.id, w.ack, w.tag, w.payload);
      break;
    case Op::kCall:
      rc = link_.Call(now_, w.chan, w.id, w.deadline, w.tag, w.payload);
      break;
    case Op::kPing:
      rc = link_.Ping(now_, w.tag);
      break;
    case Op::kCancel:
      if (Queued(w.tag)) {
        return false;  // the call it ends was not taken yet
      }
      (void)link_.Cancel(now_, w.tag);
      return true;
    case Op::kReply:
      rc = link_.Reply(now_, w.call, w.status, w.payload);
      break;
  }
  if (rc == TPP_LINK_E_WOULD_BLOCK || rc == TPP_LINK_E_NOT_OPEN) {
    return false;  // a suspending API waits here
  }
  if (w.op == Op::kReply) {
    return true;  // refused for good: the call is gone (expired, session lost)
  }
  if (rc != TPP_LINK_OK) {
    Print("refused " + std::to_string(w.tag) + " " + std::to_string(rc));
  } else if (w.op == Op::kPublish && !w.ack) {
    Print("sent " + std::to_string(w.tag));
  }
  return true;
}

/// Gives the link the commands of each lane in order, and the cancels and replies in any
/// order, after dropping replies of a lost session.
void RtPeer::Drain() {
  if (lost_seen_ != link_.lost) {  // the call ids of a lost session are void
    lane_[7].erase(std::remove_if(lane_[7].begin(), lane_[7].end(),
                                  [](const Waiting& w) { return w.op == Op::kReply; }),
                   lane_[7].end());
    lost_seen_ = link_.lost;
  }
  for (std::size_t i = 0; i < 7U; ++i) {
    while (!lane_[i].empty() && Take(lane_[i].front())) {
      lane_[i].pop_front();
    }
  }
  for (auto it = lane_[7].begin(); it != lane_[7].end();) {
    it = Take(*it) ? lane_[7].erase(it) : it + 1;
  }
}

}  // namespace tpp_interop
