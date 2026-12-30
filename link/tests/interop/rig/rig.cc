// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/rig.cc The lockstep rig: commands to the peers, their
 * events into the ledger, units through the bad links; see rig.h. @ingroup link_tests */
#include "link/tests/interop/rig/rig.h"

#include <algorithm>

#include "link/tests/interop/peer/lp.h"
#include "link/tests/soak/rng.h"

namespace tpp_interop {

/// The reboots of a run from seed: one every 1.5 to 6 s after start_ms, of a random side,
/// before last_ms.
std::vector<Restart> MakeRestarts(std::uint64_t seed, std::uint64_t start_ms,
                                  std::uint64_t last_ms) {
  tpp_soak::Rng r(seed ^ 0xBE0075ULL);
  std::vector<Restart> v;
  for (std::uint64_t t = start_ms;;) {
    t += 1500U + r.Below(4500U);
    const int side = static_cast<int>(r.Below(2));
    if (t >= last_ms) {
      return v;
    }
    v.push_back(Restart{t, side});
  }
}

/// A lockstep rig for the options o that sends items, with the reboots of the seed when o
/// asks for them.
Rig::Rig(const RunOptions& o, const std::vector<tpp_soak::Item>& items)
    : ledger(o.seed),
      sink(ledger),
      feed(items, -1),
      o_(o),
      now_(kStart),
      unit_(UnitSize(o)) {
  if (o.restarts) {
    restarts_ = MakeRestarts(o.seed, kStart, feed.EndTime());
  }
}

// NOLINTBEGIN(misc-no-recursion): a reply may bring the next request; the calls that a
// peer may have open bound the depth.
/// Sends a command to side s at the current time and handles its events; false when the
/// peer failed.
bool Rig::Cmd(int s, const std::string& line, Reply* r) {
  Side& me = side_[s];
  me.dirty = true;
  if (dead_ || !me.peer.Do(now_, line, r)) {
    if (!dead_) {
      ledger.Fail("%s", me.peer.error().c_str());
    }
    dead_ = true;
    return false;
  }
  activity_ += r->events.size();
  Dispatch(s, *r);
  return true;
}

/// Gives the event lines of r from side s to the sink, and replies to each request served
/// (or owes the reply); a LOST voids what was owed.
void Rig::Dispatch(int s, const Reply& r) {
  std::vector<Owed> fresh;
  for (const std::vector<std::string>& w : r.events) {
    Served sv;
    sink.OnEvent(s, w, &sv);
    if (w[0] == "event" && w.size() == 3U && w[1] == "LOST") {
      fresh.clear();  // the call ids of a lost session are void
      side_[s].owed.clear();
      ++side_[s].epoch;
    }
    if (sv.valid) {
      fresh.push_back(Owed{sv.call, sv.key, sv.counter});
    }
  }
  for (const Owed& o : fresh) {
    if (!TryReply(s, o)) {
      side_[s].owed.push_back(o);
    }
  }
}

/// Replies to the owed call o with the payload of the soak. @return false only when the
/// peer would block, so the reply stays owed
bool Rig::TryReply(int s, const Owed& o) {
  const std::uint32_t n = tpp_soak::ReplyLen(o_.seed, o.key, o.counter);
  std::uint8_t buf[tpp_soak::kMaxMessage];
  tpp_soak::FillPayload(o_.seed, tpp_soak::ReplyKey(o.key), o.counter, n, buf);
  Reply r;
  if (!Cmd(s,
           "reply " + std::to_string(now_) + " " + std::to_string(o.call) + " 0 " +
               ToHex(buf, n),
           &r)) {
    return true;
  }
  return r.rc != TPP_LINK_E_WOULD_BLOCK;  // any other refusal: the call is gone (expired,
                                          // session lost); drop the reply
}
// NOLINTEND(misc-no-recursion)

/// Starts the item on its side, a call or a publish with its payload, and notes it in the
/// ledger; the link's result code (WOULD_BLOCK when the peer failed).
std::int32_t Rig::Send(const tpp_soak::Item& it) {
  const int s = static_cast<int>(it.node);
  const bool call = it.kind == tpp_soak::Kind::kCall;
  const std::uint32_t key =
      tpp_soak::Key(it.node, it.chan, it.kind == tpp_soak::Kind::kBe);
  const std::uint32_t counter = ledger.Next(key);
  std::uint8_t buf[tpp_soak::kMaxMessage];
  tpp_soak::FillPayload(o_.seed, key, counter, it.len, buf);
  const std::string head = std::to_string(now_) + " " + std::to_string(it.chan) + " " +
                           std::to_string(tpp_soak::kFirstId + (counter & 0xFFU)) + " ";
  const std::uint32_t deadline =
      3000U +
      static_cast<std::uint32_t>(
          tpp_soak::Mix(o_.seed ^ key ^ (static_cast<std::uint64_t>(counter) << 20)) %
          27000U);
  const std::string kind =
      call ? std::to_string(deadline) : (it.kind == tpp_soak::Kind::kAck ? "ack" : "be");
  ledger.Begin(key, it.kind, it.len);
  Reply r;
  if (!Cmd(s,
           std::string(call ? "call " : "publish ") + head + kind + " " +
               std::to_string(MakeTag(key, counter)) + " " + ToHex(buf, it.len),
           &r)) {
    ledger.Abort(key);
    return TPP_LINK_E_WOULD_BLOCK;
  }
  if (r.rc != TPP_LINK_OK) {
    ledger.Abort(key);
  }
  return r.rc;
}

/// Moves the units of side s through its bad link until it has none or the link would
/// block, then reads its next deadline.
void Rig::Pump(int s) {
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
    if (!Cmd(s, "poll " + std::to_string(now_), &r)) {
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
  if (Cmd(s, "deadline", &r) && r.answer.size() == 2U && r.answer[0] == "deadline" &&
      !ParseU64(r.answer[1], &d)) {
    d = UINT64_MAX;
  }
  me.deadline = d;
  me.dirty = false;
}

/// Runs side s at now: its bad link, the replies it owes, its timers when due, and its
/// units.
void Rig::Step(int s) {
  Side& me = side_[s];
  (void)tpp_host_bad_advance(&me.bad, now_);
  std::deque<Owed> todo;
  todo.swap(me.owed);
  while (!todo.empty() && !dead_) {
    const Owed o = todo.front();
    todo.pop_front();
    const std::uint32_t epoch = me.epoch;
    const bool done = TryReply(s, o);
    if (me.epoch != epoch) {
      break;  // the session ended: the rest is void
    }
    if (!done) {
      me.owed.push_back(o);
    }
  }
  Reply r;
  if (me.deadline <= now_ && !dead_) {
    (void)Cmd(s, "tick " + std::to_string(now_), &r);
  }
  if (me.dirty || !me.held.empty()) {
    Pump(s);
  }
}

/// Runs the instant now until nothing more happens: the feed, then both sides. @return
/// false when it did not settle in 200000 rounds
bool Rig::Settle(std::uint64_t now) {
  now_ = now;
  for (int round = 0; round < 200000; ++round) {
    const std::uint64_t before = activity_ + started;
    started += feed.Pump(now, [this](const tpp_soak::Item& it) { return Send(it); });
    Step(0);
    Step(1);
    if (dead_ || (activity_ + started == before && !side_[0].dirty && !side_[1].dirty)) {
      return true;
    }
  }
  return false;
}

/// The next time anything is due after now: the feed, the deadlines, the bad links or a
/// reboot.
std::uint64_t Rig::Next(std::uint64_t now) const {
  std::uint64_t n = feed.NextTime();
  for (const Side& s : side_) {
    n = std::min({n, s.deadline, tpp_host_bad_next_deadline(&s.bad)});
  }
  if (next_restart_ < restarts_.size()) {
    n = std::min(n, restarts_[next_restart_].t);
  }
  return n <= now ? now + 1 : n;
}

}  // namespace tpp_interop
