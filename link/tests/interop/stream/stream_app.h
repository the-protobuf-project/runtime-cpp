// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/stream/stream_app.h The application of the streaming run:
 * three calls at a time (the shapes of spec.md section 7.7 that have a stream), driven
 * through the commands of docs/interop.md section 8 and checked on every line that comes
 * back. @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_STREAM_APP_H_
#define TPP_HOST_INTEROP_STREAM_APP_H_

#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

#include "link/tests/interop/rig/world.h"

namespace tpp_interop {

/// What a run counted.
struct StreamTally {
  /// Items that arrived once and in order: caller to callee (request stream), callee to
  /// caller (reply stream).
  std::uint64_t req_items = 0, rep_items = 0;
  /// Calls started, and how they ended: OK, UNAVAILABLE (a session was lost),
  /// DEADLINE_EXCEEDED or RESOURCE_EXHAUSTED (the peer stayed BUSY).
  std::uint32_t calls = 0, ok = 0, unavailable = 0, deadline = 0, busy = 0;
  /// STREAM_FAILED events that the callee answered with a reply.
  std::uint32_t stream_failed = 0;
};

/// The three calls of a round (request stream with one reply, one request with a reply
/// stream, both streams) and their checks.
class StreamApp : public Hook {
 public:
  /// An application over world w whose calls carry about call_items items in each stream;
  /// a round starts its calls at one side and the next round at the other.
  StreamApp(World* w, std::uint32_t call_items) : w_(w), mean_(call_items) {}
  /// Reads one line of a peer: requests, items, ritems, results and events.
  void OnEvent(const Seen& e) override;
  /// Starts the calls of the round that are not started, sends what credit allows and
  /// replies; returns the number of commands accepted.
  std::uint32_t Offer() override;
  /// Prepares the next round: three calls of a few hundred items each.
  void NextRound();
  /// True when no call of the round is open.
  bool Idle() const;
  /// The counts.
  StreamTally tally;
  /// The first failure, empty when none.
  std::string fail;

 private:
  /// One call, both ends of it.
  struct Call {
    /// The serial (also the tag), the shape (0 request stream, 1 reply stream, 2 both),
    /// the items each stream carries, the side of the caller.
    std::uint32_t serial = 0, shape = 0, n = 0;
    /// The side of the caller.
    int caller = 0;
    /// True once the call command was accepted; the time of that, and the number of lost
    /// sessions at that time.
    bool started = false;
    /// When the call started, and how many sessions had been lost by then (both sides).
    std::uint64_t start = 0, lost_then = 0;
    /// The call id at the callee (0 until its request came), the items sent and received
    /// by each end, and what is done.
    std::uint32_t call_id = 0, sent = 0, got = 0, rsent = 0, rgot = 0;
    /// The END was sent, the END arrived, the reply was sent, the result arrived, the
    /// call is gone at the callee, at the caller.
    bool ended = false, req_end = false, replied = false, done = false,
         gone_callee = false, gone_caller = false;
  };
  /// The failure, once.
  void Fail(const std::string& what);
  /// Handlers of the lines.
  void Request(int side, const std::vector<std::string>& w);
  /// An item arrived at the callee.
  void Item(int side, const std::vector<std::string>& w);
  /// An ritem arrived at the caller.
  void Ritem(int side, const std::vector<std::string>& w);
  /// A call ended at the caller.
  void Result(int side, const std::vector<std::string>& w);
  /// An event: OPEN and LOST of a session, REQUEST_END, STREAM_FAILED, CALL_CANCELLED and
  /// CALL_EXPIRED of a call being served.
  void Event(int side, const std::vector<std::string>& w);
  /// The commands for one call; returns the commands accepted.
  std::uint32_t Drive(Call* c);
  /// Sends "NAME T REST" (T is the time of the world); true when the rc is 0. WOULD_BLOCK
  /// and NOT_OPEN are waits (false); NOT_FOUND sets *gone when given; any other rc fails
  /// the run.
  bool Send(int side, const std::string& name, const std::string& rest, bool* gone);
  /// The call at the callee named by a call id, or null.
  Call* Served(int side, std::uint32_t id);

  /// The world, and the mean items of a stream.
  World* w_;
  /// See the constructor.
  std::uint32_t mean_;
  /// The calls (their addresses stay), by serial.
  std::deque<Call> calls_;
  /// The call of each shape that is open now, or null.
  Call* cur_[3] = {};
  /// Served calls by side and call id.
  std::map<std::uint32_t, Call*> served_[2];
  /// Rounds prepared; the serial of the next call.
  std::uint32_t round_ = 0, serial_ = 0;
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_STREAM_APP_H_
