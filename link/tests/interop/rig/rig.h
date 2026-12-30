// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/rig.h The lockstep run: two peer processes, a bad link in
 * each direction, a virtual clock owned here, and the ledger of the soak.
 * @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_RIG_H_
#define TPP_HOST_INTEROP_RIG_H_

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "link/tests/badlink/badlink.h"
#include "link/tests/interop/peer/feed.h"
#include "link/tests/interop/rig/remote.h"
#include "link/tests/interop/rig/run.h"
#include "link/tests/interop/rig/sink.h"
#include "link/tests/soak/ledger.h"

namespace tpp_interop {

/// A reboot of one side at a virtual time.
struct Restart {
  /// When, and which side (0 = A, 1 = B).
  std::uint64_t t;
  /// The side.
  int side;
};

/// Reboots drawn from the seed: the first 1.5 to 6 s into the run, then the same gap
/// again and again, until last_ms; the same whatever the number of messages (a prefix of
/// the same series).
std::vector<Restart> MakeRestarts(std::uint64_t seed, std::uint64_t start_ms,
                                  std::uint64_t last_ms);

/// A reply that was refused with WOULD_BLOCK and is offered again at every step.
struct Owed {
  /// The call to answer, the stream of the request and its counter.
  std::uint32_t call, key, counter;
};

/// The rig of one lockstep run.
class Rig {
 public:
  /// Prepares the run of o with the traffic items.
  Rig(const RunOptions& o, const std::vector<tpp_soak::Item>& items);
  /// Starts and initialises both peers and brings them up at kStart; false when that
  /// failed (the ledger holds the reason).
  bool Setup();
  /// Runs rounds at the instant now until nothing moves any more; false on a livelock.
  bool Settle(std::uint64_t now);
  /// The earliest time that needs a step after now, or UINT64_MAX.
  std::uint64_t Next(std::uint64_t now) const;
  /// Reboots the sides whose time has come.
  void Reboots(std::uint64_t now);
  /// Adds the counters of both peers to rep, then stops them.
  void Finish(tpp_soak::Report* rep);
  /// Units stored in both bad links.
  std::uint32_t Stored() const {
    return tpp_host_bad_stored(&side_[0].bad) + tpp_host_bad_stored(&side_[1].bad);
  }
  /// Replies waiting for a free channel.
  std::size_t OwedReplies() const {
    return side_[0].owed.size() + side_[1].owed.size();
  }
  /// True when a peer failed (its process is gone or broke the grammar); the text is in
  /// the ledger.
  bool dead() const {
    return dead_;
  }
  /// The ledger of the run and the traffic.
  tpp_soak::Ledger ledger;
  /// What the event lines say, and the traffic.
  Sink sink;
  /// The traffic.
  Feed feed;
  /// Items accepted so far.
  std::uint32_t started = 0;

 private:
  /// One side: its process, the bad link of its sending direction, and what is waiting.
  struct Side {
    /// The rig and the index of this side (0 = A, 1 = B), for the inner send of the bad
    /// link.
    Rig* rig = nullptr;
    /// The index.
    int index = 0;
    /// The peer.
    RemotePeer peer;
    /// The bad link its units go through, and its storage and ops.
    tpp_host_bad bad = {};
    /// Slots of the bad link.
    std::vector<tpp_host_bad_slot> slots;
    /// Bytes of the bad link.
    std::vector<std::uint8_t> data;
    /// The inner transport (delivers to the other peer) and the wrapped ops.
    tpp_link_transport_ops inner = {}, ops = {};
    /// A unit taken from the peer that the bad link refused.
    std::vector<std::uint8_t> held;
    /// Replies to offer again.
    std::deque<Owed> owed;
    /// True when the peer may have something to send or a new deadline.
    bool dirty = true;
    /// A number that grows when the session of the peer ended (its owed replies are
    /// void).
    std::uint32_t epoch = 0;
    /// The peer's last answer to deadline.
    std::uint64_t deadline = UINT64_MAX;
    /// Counters collected before reboots, and the sums for the report.
    std::uint32_t retransmits = 0, busy = 0, no_slot = 0;
  };
  /// Starts the item on its side; the link's result code.
  std::int32_t Send(const tpp_soak::Item& it);
  /// Sends a command to side s at the current time; handles its events; false when the
  /// peer failed.
  bool Cmd(int s, const std::string& line, Reply* r);
  /// Handles the event lines of a reply of side s.
  void Dispatch(int s, const Reply& r);
  /// Offers a reply; true when it is done with.
  bool TryReply(int s, const Owed& o);
  /// One step of side s: due units leave the bad link, owed replies are offered, due
  /// timers run, the units of the peer are taken.
  void Step(int s);
  /// Takes units from side s until none, giving each to the bad link; then asks for its
  /// deadline.
  void Pump(int s);
  /// Adds the counters line of side s to its sums.
  void Collect(int s);
  /// The inner send of a bad link: the unit becomes an rx command to the other peer.
  static std::int32_t Deliver(void* user, const std::uint8_t* unit, std::uint32_t len);
  /// The inner receive of a bad link (never used: only the send direction is spoiled).
  static std::int32_t NoReceive(void* user, std::uint8_t* buf, std::uint32_t cap,
                                std::uint32_t* len);

  /// The options.
  RunOptions o_;
  /// The two sides.
  Side side_[2];
  /// The reboots to come.
  std::vector<Restart> restarts_;
  /// The next reboot.
  std::size_t next_restart_ = 0;
  /// The current virtual time.
  std::uint64_t now_ = 0;
  /// A number that grows whenever anything moved.
  std::uint64_t activity_ = 0;
  /// True after a peer failed.
  bool dead_ = false;
  /// The unit size.
  std::uint32_t unit_;
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_RIG_H_
