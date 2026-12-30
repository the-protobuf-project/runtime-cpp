// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/interop/runs/rt_lines.cc The lines of the real-time peers and what the orchestrator does with them: grammar, ledger, replies; see rt_run.h. @ingroup link_tests */
#include <poll.h>

#include <chrono>
#include <thread>

#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/runs/rt_run.h"
#include "link/tests/soak/rng.h"

namespace tpp_interop {

/// Reads what peer s wrote and handles each whole line; the end of its output marks it as not live.
void RtRun::Read(int s) {
  RtSide& me = side_[s];
  const bool more = me.proc.Fill();
  std::string line;
  while (me.proc.PopLine(&line)) {
    Handle(s, line);
  }
  if (!more) {
    me.live = false;
  }
}

/// Reads the lines of both live peers, waiting at most wait_ms for the first, for up to 64 rounds.
void RtRun::Pump(int wait_ms) {
  for (int round = 0; round < 64; ++round) {
    pollfd fds[2];
    int who[2];
    nfds_t n = 0;
    for (int s = 0; s < 2; ++s) {
      if (side_[s].live) {
        who[n] = s;
        fds[n++] = pollfd{side_[s].proc.fd(), POLLIN, 0};
      }
    }
    if (n == 0U) {
      if (round == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(wait_ms));
      }
      return;
    }
    if (poll(fds, n, round == 0 ? wait_ms : 0) <= 0) {
      return;
    }
    for (nfds_t i = 0; i < n; ++i) {
      if (fds[i].revents != 0) {
        Read(who[i]);
      }
    }
  }
}

/// True when neither peer has a command without an ending line.
bool RtRun::Quiet() const {
  return side_[0].open.empty() && side_[1].open.empty();
}

/// Fails the ledger for a peer that ended before quit, or a command without an ending line after the bound.
void RtRun::Watch() {
  for (int s = 0; s < 2; ++s) {
    const RtSide& me = side_[s];
    if (!me.live && !me.down && !quit_) {
      ledger_.Fail("peer %c ended before it was told to", s == 0 ? 'A' : 'B');
    }
    for (const auto& [tag, op] : me.open) {
      if (Ms() - op.at > bound_ms_) {
        ledger_.Fail("peer %c: no ending line for tag %u (%s) within %u ms", s == 0 ? 'A' : 'B', tag,
                     op.kind == 'c' ? "call" : (op.kind == 'a' ? "acknowledged publish" : "best-effort publish"), bound_ms_);
        return;
      }
    }
  }
}

/// Sends item it to its peer as a publish or call command, within the window of its channel. @return TPP_LINK_E_WOULD_BLOCK when it has to wait (peer down, window full or not reading)
std::int32_t RtRun::Issue(const tpp_soak::Item& it) {
  RtSide& me = side_[it.node];
  if (me.down || !me.live) {
    return TPP_LINK_E_WOULD_BLOCK;  // the item waits for the process (head of line, as for a full link)
  }
  std::uint32_t waiting = 0;  // the window: a peer that cannot keep up is not given an ever longer queue, so the bound of an ending line means something
  for (const auto& e : me.open) {
    waiting += e.second.chan == it.chan ? 1U : 0U;
  }
  if (waiting >= o_.window) {
    return TPP_LINK_E_WOULD_BLOCK;
  }
  const bool call = it.kind == tpp_soak::Kind::kCall;
  const std::uint32_t key = tpp_soak::Key(it.node, it.chan, it.kind == tpp_soak::Kind::kBe);
  const std::uint32_t counter = ledger_.Next(key), tag = MakeTag(key, counter);
  std::uint8_t buf[tpp_soak::kMaxMessage];
  tpp_soak::FillPayload(o_.seed, key, counter, it.len, buf);
  const std::uint32_t deadline = 3000U + static_cast<std::uint32_t>(tpp_soak::Mix(o_.seed ^ key ^ (static_cast<std::uint64_t>(counter) << 20)) % 27000U);
  const std::string kind = call ? std::to_string(deadline) : (it.kind == tpp_soak::Kind::kAck ? "ack" : "be");
  const std::string cmd = std::string(call ? "call 0 " : "publish 0 ") + std::to_string(it.chan) + " " +
                          std::to_string(tpp_soak::kFirstId + (counter & 0xFFU)) + " " + kind + " " + std::to_string(tag) + " " + ToHex(buf, it.len);
  ledger_.Begin(key, it.kind, it.len);
  me.open[tag] = Open{Ms(), call ? 'c' : (it.kind == tpp_soak::Kind::kAck ? 'a' : 'b'), it.chan};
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

/// Adds the retransmits, refused_busy and drop_no_slot of the counters line w to the report.
void RtRun::AddCounters(const std::vector<std::string>& w) {
  std::uint64_t r = 0, b = 0, n = 0;
  if (w.size() != 11U || !ParseU64(w[3], &r) || !ParseU64(w[9], &b) || !ParseU64(w[10], &n)) {
    return;  // retransmits, refused_busy, drop_no_slot
  }
  rep_.retransmits += static_cast<std::uint32_t>(r);
  rep_.busy += static_cast<std::uint32_t>(b);
  rep_.no_slot += static_cast<std::uint32_t>(n);
}

/// Ends the command with tag of peer s by the line what. @return false, failing the ledger, when no command has the tag or it is of another kind
bool RtRun::End(int s, std::uint32_t tag, const char* what) {
  RtSide& me = side_[s];
  const auto it = me.open.find(tag);
  const char name = s == 0 ? 'A' : 'B';
  if (it == me.open.end()) {
    ledger_.Fail("peer %c: '%s' for tag %u, which has no command waiting (never started, or ended twice)", name, what, tag);
    return false;
  }
  const char kind = it->second.kind;
  me.open.erase(it);
  const bool fits =
      std::string(what) == "sent" ? kind == 'b' : (std::string(what) == "done" ? kind == 'a' : (std::string(what) == "result" ? kind == 'c' : true));
  if (!fits) {
    ledger_.Fail("peer %c: '%s' for tag %u, which is not that kind of command", name, what, tag);
  }
  return fits;
}

/// Handles one line of peer s: the banner, the endings of commands, requests (answered), deliveries, events and counters; anything else fails the ledger.
void RtRun::Handle(int s, const std::string& line) {
  RtSide& me = side_[s];
  const char name = s == 0 ? 'A' : 'B';
  ledger_.now_ms = Ms();
  Trace(s, '<', line);
  if (!me.banner) {
    me.banner = true;
    if (line != kBanner) {
      ledger_.Fail("peer %c did not start with the line '%s' (got '%s')", name, kBanner, line.c_str());
    }
    return;
  }
  const std::vector<std::string> w = Split(line);
  std::uint64_t tag = 0;
  const std::string c = w.empty() ? "" : w[0];
  const bool tagged = w.size() >= 2U && ParseU64(w[1], &tag) && tag <= UINT32_MAX;
  if (c == "sent" || c == "refused") {
    std::int32_t rc = 0;
    if (!tagged || w.size() != (c == "sent" ? 2U : 3U) || (c == "refused" && !ParseI32(w[2], &rc))) {
      return ledger_.Fail("peer %c: malformed %s line", name, c.c_str());
    }
    const auto it = me.open.find(static_cast<std::uint32_t>(tag));
    const char kind = it == me.open.end() ? 'b' : it->second.kind;
    if (!End(s, static_cast<std::uint32_t>(tag), c.c_str()) || c == "sent") {
      return;
    }
    if (kind == 'c' && rc == TPP_LINK_E_UNSUPPORTED) {
      ++rep_.skipped_calls;
    } else {
      ledger_.Fail("peer %c refused the command with tag %llu with result %d", name, static_cast<unsigned long long>(tag), rc);
    }
    if (kind != 'b') {
      ledger_.OnResult(static_cast<std::uint32_t>(tag) >> 16U, static_cast<std::uint32_t>(tag) & 0xFFFFU, rc, nullptr, 0);
    }
  } else if (c == "done" || c == "result") {
    if (!tagged || End(s, static_cast<std::uint32_t>(tag), c.c_str())) {
      sink_.OnEvent(s, w, nullptr);  // the sink fails the ledger for a line that does not parse
    }
  } else if (c == "request") {
    if (tagged && !served_.insert({s, sink_.session(s), static_cast<std::uint32_t>(tag)}).second) {
      ledger_.Fail("peer %c: the handler ran twice for call id %llu in one session", name, static_cast<unsigned long long>(tag));
    }
    Served sv;
    sink_.OnEvent(s, w, &sv);
    if (sv.valid) {
      Answer(s, sv);
    }
  } else if (c == "message" || c == "event") {
    sink_.OnEvent(s, w, nullptr);
  } else if (c == "counters") {
    AddCounters(w);
  } else if (c == "err") {
    ledger_.Fail("peer %c: %s", name, line.c_str());
  } else if (c != "bye") {
    ledger_.Fail("peer %c sent a line outside the grammar: %s", name, line.c_str());
  }
}

}  // namespace tpp_interop
