// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/interop/peer/rt/rt_peer.cc The real-time peer: its loop, its command queue and its clock; see rt_peer.h and docs/interop.md section 6. @ingroup link_tests */
#include "link/tests/interop/peer/rt/rt_peer.h"

#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>

#include "link/tests/interop/peer/lp.h"

namespace tpp_interop {
namespace {
/// The longest sleep in ms: the loop looks at the timers at least this often.
constexpr std::uint64_t kMaxSleepMs = 5;
/// The queue of a command: its channel (at most 6), 0 for a ping, 7 for a cancel or a reply.
std::size_t LaneOf(const Waiting& w) {
  if (w.op == Op::kPing) {
    return 0;
  }
  return w.op == Op::kPublish || w.op == Op::kCall ? std::min<std::size_t>(w.chan, 6U) : 7U;
}
}  // namespace

/// A real-time peer with the options a, its clock starting now.
RtPeer::RtPeer(const RtArgs& a) : a_(a), t0_(std::chrono::steady_clock::now()), link_(&RtPeer::Emit, this) {
  link_.fault = a.fault;
  link_.security = a.sec;
}

/// The time of the peer in ms: 1000 plus the time since it started.
std::uint64_t RtPeer::Now() const {
  return 1000U + static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0_).count());
}

/// Writes line, and a newline, to stdout at once.
void RtPeer::Print(const std::string& line) const {
  std::fwrite((line + "\n").data(), 1, line.size() + 1U, stdout);
  std::fflush(stdout);
}

/// Writes line for the peer behind ctx.
void RtPeer::Emit(void* ctx, const std::string& line) {
  static_cast<RtPeer*>(ctx)->Print(line);
}

/// Runs one command line: init, quit, close and counters at once, the others queued for the link.
void RtPeer::OnLine(const std::string& line) {
  const Parsed p = ParseCommand(line, true);
  if (!p.why.empty()) {
    return Print("err " + p.why);
  }
  const std::string& c = p.words[0];
  if (c == "quit") {
    quit_ = true;
    return;
  }
  if (c == "init") {
    (void)Init(p.n);
    return;
  }
  if (!ready_) {
    return Print("err not initialised");
  }
  const auto u = [&p](std::size_t i) { return static_cast<std::uint32_t>(p.n[i]); };
  Waiting w;
  w.payload = p.b;
  if (c == "close") {
    (void)link_.Close(now_);  // the open results end UNAVAILABLE, in callbacks
    closed_ = true;
    for (std::deque<Waiting>& lane : lane_) {
      for (const Waiting& q : lane) {
        EndClosed(q);
      }
      lane.clear();
    }
    return;
  }
  if (c == "counters") {
    tpp_link_counters k;
    return Print(link_.Counters(&k) == TPP_LINK_OK ? CountersLine(k) : "err counters failed");
  }
  if (c == "publish" || c == "call") {
    w.op = c == "call" ? Op::kCall : Op::kPublish;
    w.chan = u(1), w.id = u(2), w.tag = u(4);
    w.ack = p.n[3] != 0U;
    w.deadline = c == "call" ? u(3) : 0U;
  } else if (c == "ping" || c == "cancel") {
    w.op = c == "ping" ? Op::kPing : Op::kCancel;
    w.tag = u(1);
  } else {  // reply
    w.op = Op::kReply;
    w.call = u(1), w.status = u(2);
  }
  Add(std::move(w));
}

/// Ends a command left waiting at a close: a call with UNAVAILABLE, a ping or an acknowledged publish done with 14, a best-effort publish refused.
void RtPeer::EndClosed(const Waiting& w) const {
  const std::string tag = std::to_string(w.tag);
  if (w.op == Op::kCall) {
    Print("result " + tag + " 14 -");  // UNAVAILABLE, as the open results of the close
  } else if (w.op == Op::kPing || (w.op == Op::kPublish && w.ack)) {
    Print("done " + tag + " 14");
  } else if (w.op == Op::kPublish) {
    Print("refused " + tag + " " + std::to_string(TPP_LINK_E_NOT_OPEN));  // a best-effort publish has no status ending
  }
}

/// Queues w in its lane (or ends it when the session is closed) and gives the link what it can take.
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
    if (std::any_of(lane_[i].begin(), lane_[i].end(), [tag](const Waiting& w) { return w.tag == tag; })) {
      return true;
    }
  }
  return false;
}

/// Gives w to the link. @return false when it has to wait (the link would block, is not open, or a cancel's call is still queued)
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

/// Gives the link the commands of each lane in order, and the cancels and replies in any order, after dropping replies of a lost session.
void RtPeer::Drain() {
  if (lost_seen_ != link_.lost) {  // the call ids of a lost session are void
    lane_[7].erase(std::remove_if(lane_[7].begin(), lane_[7].end(), [](const Waiting& w) { return w.op == Op::kReply; }), lane_[7].end());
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

/// Waits for stdin or the socket, at most until the next deadline, and runs the whole lines read. @return true on quit or the end of stdin
bool RtPeer::Wait() {
  std::uint64_t ms = kMaxSleepMs;
  if (ready_) {
    const std::uint64_t d = std::min(link_.Deadline(), a_.can ? UINT64_MAX : tpp_host_bad_next_deadline(&bad_));
    ms = more_ ? 0U : (d <= now_ ? 1U : std::min(d - now_, kMaxSleepMs));
  }
  pollfd fds[2] = {{0, POLLIN, 0}, {Fd(), POLLIN, 0}};
  bool eof = false;
  if (poll(fds, 2, static_cast<int>(ms)) > 0 && (fds[0].revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) != 0) {
    char b[65536];
    const ssize_t n = read(0, b, sizeof b);
    if (n > 0) {
      in_.append(b, static_cast<std::size_t>(n));
    } else {
      eof = true;
    }
  }
  for (std::size_t at; !quit_ && (at = in_.find('\n')) != std::string::npos;) {
    now_ = Now();
    const std::string line = in_.substr(0, at);
    in_.erase(0, at + 1U);
    OnLine(line);
  }
  return quit_ || eof;
}

/// Runs the loop until quit or the end of stdin, then prints the counters and "bye". @return 0
int RtPeer::Run() {
  std::printf("%s\n", kBanner);
  std::fflush(stdout);
  do {
    now_ = Now();
    if (ready_ && a_.can) {
      more_ = StepCan();
      Drain();
    } else if (ready_) {
      (void)tpp_host_bad_advance(&bad_, now_);
      (void)tpp_host_pump_step(&pump_, now_);
      Drain();
    }
  } while (!Wait());
  tpp_link_counters k;
  if (ready_ && link_.Counters(&k) == TPP_LINK_OK) {
    Print(CountersLine(k));
  } else if (!ready_) {
    Print("counters 0 0 0 0 0 0 0 0 0 0");  // Q231: no link to read them from
  }
  if (a_.can) {
    PrintCanCounters();
  }
  Print("bye");
  return 0;
}

}  // namespace tpp_interop
