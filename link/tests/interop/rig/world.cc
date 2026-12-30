// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/world.cc The world of two peers on a virtual clock: its
 * commands, its instants and its clock (the setup is in world_setup.cc); see world.h.
 * @ingroup link_tests */
#include "link/tests/interop/rig/world.h"

#include <algorithm>

#include "link/tests/interop/peer/lp.h"

namespace tpp_interop {
namespace {
/// Rounds of one instant before the world calls it a livelock.
constexpr int kMaxRounds = 200000;
}  // namespace

/// Sends line to peer s and logs its events, following the opens and losses. @return
/// false when the peer failed (the world is then dead)
bool World::Do(int s, const std::string& line, Reply* r) {
  Side& me = side_[s];
  me.dirty = true;
  if (dead_ || !me.peer.Do(now_, line, r)) {
    if (!dead_) {
      error_ = me.peer.error();
    }
    dead_ = true;
    return false;
  }
  for (const std::vector<std::string>& w : r->events) {
    const Seen e{now_, s, w};
    log_.push_back(e);
    inbox_.push_back(e);
    if (w[0] == "event" && w.size() >= 2U && w[1] == "OPEN") {
      open_[s] = true, ++opened[s];
    }
    if (w[0] == "event" && w.size() >= 2U && w[1] == "LOST") {
      open_[s] = false, ++lost[s];
    }
  }
  activity_ += r->events.size();
  return true;
}

/// Moves the units of side s through its bad link until it has none or the link would
/// block, then reads its next deadline.
void World::Pump(int s) {
  Side& me = side_[s];
  while (!dead_) {
    if (!me.held.empty()) {
      if (me.ops.send(me.ops.user, me.held.data(),
                      static_cast<std::uint32_t>(me.held.size())) ==
          TPP_LINK_E_WOULD_BLOCK) {
        break;  // keep it, ask for no other
      }
      me.held.clear();
    }
    Reply r;
    if (!Do(s, "poll " + std::to_string(now_), &r)) {
      return;
    }
    if (r.answer.size() != 2U || r.answer[0] != "unit" ||
        !FromHex(r.answer[1], &me.held)) {
      break;
    }
    ++activity_;
  }
  Reply r;
  std::uint64_t d = UINT64_MAX;
  if (Do(s, "deadline", &r) && r.answer.size() == 2U && r.answer[0] == "deadline" &&
      !ParseU64(r.answer[1], &d)) {
    d = UINT64_MAX;
  }
  me.deadline = d;
  me.dirty = false;
}

/// Runs side s at now: its bad link, its timers when due, and its units.
void World::Step(int s) {
  Side& me = side_[s];
  (void)tpp_host_bad_advance(&me.bad, now_);
  Reply r;
  if (me.deadline <= now_ && !dead_) {
    (void)Do(s, "tick " + std::to_string(now_), &r);
  }
  if (me.dirty || !me.held.empty()) {
    Pump(s);
  }
}

/// Runs the instant until nothing more happens, giving the new events to hook and taking
/// what it offers. @return false when the world died or livelocked
bool World::Settle(Hook* hook) {
  for (int round = 0; round < kMaxRounds; ++round) {
    const std::uint64_t before = activity_;
    while (!inbox_.empty() && !dead_) {
      const Seen e = inbox_.front();
      inbox_.pop_front();
      if (hook != nullptr) {
        hook->OnEvent(e);
      }
    }
    if (hook != nullptr) {
      activity_ += hook->Offer();
    }
    Step(0);
    Step(1);
    if (dead_) {
      return false;
    }
    if (activity_ == before && inbox_.empty() && !side_[0].dirty && !side_[1].dirty) {
      return true;
    }
  }
  error_ = "livelock: the instant did not settle after " + std::to_string(kMaxRounds) +
           " rounds";
  dead_ = true;
  return false;
}

/// Moves the clock to the next deadline when it is not past limit (else to limit).
/// @return false when it went to limit
bool World::Advance(std::uint64_t limit) {
  std::uint64_t n = UINT64_MAX;
  for (const Side& s : side_) {
    n = std::min({n, s.deadline, tpp_host_bad_next_deadline(&s.bad)});
  }
  if (n <= now_) {
    n = now_ + 1;
  }
  if (n > limit) {
    if (limit != UINT64_MAX && limit > now_) {
      now_ = limit;
    }
    return false;
  }
  now_ = n;
  return true;
}

/// Stops both peers unless the world is dead.
void World::Stop() {
  for (Side& s : side_) {
    if (!dead_) {
      s.peer.Stop(now_);
    }
  }
}

/// The counters of both bad links, added together.
tpp_host_bad_counters World::Bad() const {
  tpp_host_bad_counters t = {};
  for (const Side& s : side_) {
    tpp_host_bad_counters c = {};
    tpp_host_bad_stats(&s.bad, &c);
    t.in += c.in, t.out += c.out, t.dropped += c.dropped, t.repeated += c.repeated,
        t.reordered += c.reordered, t.delayed += c.delayed, t.corrupted += c.corrupted;
  }
  return t;
}

}  // namespace tpp_interop
