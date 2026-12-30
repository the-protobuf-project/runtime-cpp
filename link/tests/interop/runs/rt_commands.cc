// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/runs/rt_commands.cc The commands the orchestrator sends the
 * real-time peers (publishes, calls, replies) and the watch on their ending lines; see
 * rt_run.h. @ingroup link_tests */
#include <string>

#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/runs/rt_run.h"
#include "link/tests/soak/rng.h"

namespace tpp_interop {

/// True when neither peer has a command without an ending line.
bool RtRun::Quiet() const {
  return side_[0].open.empty() && side_[1].open.empty();
}

/// Fails the ledger for a peer that ended before quit, or a command without an ending
/// line after the bound.
void RtRun::Watch() {
  for (int s = 0; s < 2; ++s) {
    const RtSide& me = side_[s];
    if (!me.live && !me.down && !quit_) {
      ledger_.Fail("peer %c ended before it was told to", s == 0 ? 'A' : 'B');
    }
    for (const auto& [tag, op] : me.open) {
      if (Ms() - op.at > bound_ms_) {
        ledger_.Fail("peer %c: no ending line for tag %u (%s) within %u ms",
                     s == 0 ? 'A' : 'B', tag,
                     op.kind == 'c' ? "call"
                                    : (op.kind == 'a' ? "acknowledged publish"
                                                      : "best-effort publish"),
                     bound_ms_);
        return;
      }
    }
  }
}

/// Sends item it to its peer as a publish or call command, within the window of its
/// channel. @return TPP_LINK_E_WOULD_BLOCK when it has to wait (peer down, window full or
/// not reading)
std::int32_t RtRun::Issue(const tpp_soak::Item& it) {
  RtSide& me = side_[it.node];
  if (me.down || !me.live) {
    return TPP_LINK_E_WOULD_BLOCK;  // the item waits for the process (head of line, as
                                    // for a full link)
  }
  std::uint32_t waiting =
      0;  // the window: a peer that cannot keep up is not given an ever longer queue, so
          // the bound of an ending line means something
  for (const auto& e : me.open) {
    waiting += e.second.chan == it.chan ? 1U : 0U;
  }
  if (waiting >= o_.window) {
    return TPP_LINK_E_WOULD_BLOCK;
  }
  const bool call = it.kind == tpp_soak::Kind::kCall;
  const std::uint32_t key =
      tpp_soak::Key(it.node, it.chan, it.kind == tpp_soak::Kind::kBe);
  const std::uint32_t counter = ledger_.Next(key), tag = MakeTag(key, counter);
  std::uint8_t buf[tpp_soak::kMaxMessage];
  tpp_soak::FillPayload(o_.seed, key, counter, it.len, buf);
  const std::uint32_t deadline =
      3000U +
      static_cast<std::uint32_t>(
          tpp_soak::Mix(o_.seed ^ key ^ (static_cast<std::uint64_t>(counter) << 20)) %
          27000U);
  const std::string kind =
      call ? std::to_string(deadline) : (it.kind == tpp_soak::Kind::kAck ? "ack" : "be");
  const std::string cmd = std::string(call ? "call 0 " : "publish 0 ") +
                          std::to_string(it.chan) + " " +
                          std::to_string(tpp_soak::kFirstId + (counter & 0xFFU)) + " " +
                          kind + " " + std::to_string(tag) + " " + ToHex(buf, it.len);
  ledger_.Begin(key, it.kind, it.len);
  me.open[tag] =
      Open{Ms(), call ? 'c' : (it.kind == tpp_soak::Kind::kAck ? 'a' : 'b'), it.chan};
  Trace(static_cast<int>(it.node), '>', cmd);
  if (!me.proc.WriteLine(cmd)) {
    ledger_.Abort(key);
    me.open.erase(tag);
    ledger_.Fail("peer %c does not read commands any more", it.node == 0U ? 'A' : 'B');
    return TPP_LINK_E_WOULD_BLOCK;
  }
  return TPP_LINK_OK;
}

/// Sends peer s the reply of the soak to the served call sv.
void RtRun::Answer(int s, const Served& sv) {
  const std::uint32_t n = tpp_soak::ReplyLen(o_.seed, sv.key, sv.counter);
  std::uint8_t buf[tpp_soak::kMaxMessage];
  tpp_soak::FillPayload(o_.seed, tpp_soak::ReplyKey(sv.key), sv.counter, n, buf);
  const std::string cmd = "reply 0 " + std::to_string(sv.call) + " 0 " + ToHex(buf, n);
  Trace(s, '>', cmd);
  (void)side_[s].proc.WriteLine(cmd);  // a peer that is gone is noticed by Watch
}

}  // namespace tpp_interop
