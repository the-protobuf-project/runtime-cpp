// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/world.h Two peers over two bad links on a virtual clock,
 * with no ledger of messages: what the streaming scenarios and the streaming run stand on
 * (docs/interop.md section 8.4). @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_WORLD_H_
#define TPP_HOST_INTEROP_WORLD_H_

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "link/tests/badlink/badlink.h"
#include "link/tests/interop/rig/remote.h"
#include "link/tests/interop/rig/run.h"

namespace tpp_interop {

/// One event line of a peer, split into words, with the virtual time at which it was
/// read.
struct Seen {
  /// The time, and the side (0 = A, 1 = B).
  std::uint64_t t = 0;
  /// The side.
  int side = 0;
  /// The words of the line (message, request, done, result, event, item or ritem first).
  std::vector<std::string> w;
};

/// What an application does while the world moves: it reads event lines and offers what
/// it has waiting.
class Hook {
 public:
  /// A hook is deleted through its base.
  virtual ~Hook() = default;
  /// An event line was read; the hook may send commands (they are answered before the
  /// next line is handed over).
  virtual void OnEvent(const Seen& e) = 0;
  /// Offers what the application has waiting (items, replies, new calls), once per round;
  /// returns the number of commands the link accepted.
  virtual std::uint32_t Offer() = 0;
};

/// Two peer processes, a bad link in each sending direction and a clock that only moves
/// when asked.
class World {
 public:
  /// A world of the peers and the seed of o and the bad-link profile o.profile.
  explicit World(const RunOptions& o);
  /// Starts both peers, sends init with the stream windows of o and up at the start time;
  /// false when that failed (error() says why).
  bool Start();
  /// Sends line to side s at the current time; its event lines are logged and queued for
  /// the hook. False when the peer failed.
  bool Do(int s, const std::string& line, Reply* r);
  /// Moves units and runs timers at this instant, handing events to hook (may be null)
  /// and offering, until nothing moves; false when a peer failed.
  bool Settle(Hook* hook);
  /// Moves the clock to the next time something is due (a peer timer or a held unit) when
  /// that is at most limit; else to limit (when it is finite) and false.
  bool Advance(std::uint64_t limit);
  /// Sends quit to both peers and waits for them.
  void Stop();
  /// The virtual time.
  std::uint64_t now() const {
    return now_;
  }
  /// True after a peer failed.
  bool dead() const {
    return dead_;
  }
  /// What went wrong.
  const std::string& error() const {
    return error_;
  }
  /// Every event line of both peers so far.
  const std::vector<Seen>& log() const {
    return log_;
  }
  /// True while the side's session is open (between its OPEN and its LOST).
  bool open(int s) const {
    return open_[s];
  }
  /// Sessions opened and lost, by side.
  std::uint32_t opened[2] = {}, lost[2] = {};
  /// What the two bad links did, both directions together.
  tpp_host_bad_counters Bad() const;
  /// The unit size of the run.
  std::uint32_t unit() const {
    return unit_;
  }

 private:
  /// One side: its process, the bad link of its sending direction, and what it holds.
  struct Side {
    /// The world and the index of this side.
    World* world = nullptr;
    /// The index.
    int index = 0;
    /// The peer.
    RemotePeer peer;
    /// The bad link, its slots and bytes, the inner transport and the wrapped one.
    tpp_host_bad bad = {};
    /// Slots of the bad link.
    std::vector<tpp_host_bad_slot> slots;
    /// Bytes of the bad link.
    std::vector<std::uint8_t> data;
    /// Inner transport (delivers to the other peer) and the wrapped ops.
    tpp_link_transport_ops inner = {}, ops = {};
    /// A unit taken from the peer that the bad link refused.
    std::vector<std::uint8_t> held;
    /// True when the peer may have something to send or a new deadline.
    bool dirty = true;
    /// The peer's last answer to deadline.
    std::uint64_t deadline = UINT64_MAX;
  };
  /// Builds the bad link of side s; false when it did not initialise.
  bool Wire(int s);
  /// One step of side s: due units leave the bad link, a due timer runs, the units of the
  /// peer are taken.
  void Step(int s);
  /// Takes units from side s until none, giving each to the bad link; then asks for its
  /// deadline.
  void Pump(int s);
  /// The inner send of a bad link: the unit becomes an rx command to the other peer.
  static std::int32_t Deliver(void* user, const std::uint8_t* unit, std::uint32_t len);
  /// The inner receive of a bad link (never used).
  static std::int32_t NoReceive(void* user, std::uint8_t* buf, std::uint32_t cap,
                                std::uint32_t* len);

  /// The options.
  RunOptions o_;
  /// The two sides.
  Side side_[2];
  /// Event lines read and not yet handed to a hook, and all of them.
  std::deque<Seen> inbox_;
  /// Every event line.
  std::vector<Seen> log_;
  /// The clock.
  std::uint64_t now_ = kStart;
  /// Grows whenever anything moved.
  std::uint64_t activity_ = 0;
  /// Sessions open now.
  bool open_[2] = {};
  /// True after a peer failed.
  bool dead_ = false;
  /// The reason.
  std::string error_;
  /// The unit size.
  std::uint32_t unit_;
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_WORLD_H_
