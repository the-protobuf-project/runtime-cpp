// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/stream/stream_app.cc The application of the streaming run;
 * see stream_app.h and docs/interop.md section 8.5. @ingroup link_tests */
#include "link/tests/interop/stream/stream_app.h"

#include "link/tests/interop/stream/stream_app_util.h"
#include "link/tests/interop/stream/stream_items.h"

namespace tpp_interop {
using namespace stream_app;  // NOLINT(google-build-using-namespace): the shared constants
                             // of the run

/// Keeps what, with the time, as the failure of the run when nothing failed before.
void StreamApp::Fail(const std::string& what) {
  if (fail.empty()) {
    fail = what + " (at " + std::to_string(w_->now() - kStart) + " ms)";
  }
}

/// Starts a round: one new call of each of the three shapes, its item count around the
/// mean, the caller side changing each round.
void StreamApp::NextRound() {
  for (std::uint32_t k = 0; k < 3; ++k) {
    Call c;
    c.serial = ++serial_, c.shape = k,
    c.n = mean_ * 7U / 10U + (round_ * 211U + k * 97U) % (mean_ * 6U / 10U + 1U),
    c.caller = static_cast<int>(round_ & 1U);
    calls_.push_back(c);
    cur_[k] = &calls_.back();
  }
  ++round_;
}

/// True when every call of the round has ended.
bool StreamApp::Idle() const {
  for (const Call* c : cur_) {
    if (c != nullptr && !c->done) {
      return false;
    }
  }
  return true;
}

/// The call that side serves under call id, null when there is none.
StreamApp::Call* StreamApp::Served(int side, std::uint32_t id) {
  const auto it = served_[side].find(id);
  return it == served_[side].end() ? nullptr : it->second;
}

/// Sends command name with the time and rest to side. @param gone set when the link
/// answers NOT_FOUND (the call is gone) @return true when the link took it; would-block
/// and not-open are quiet, other refusals fail the run
bool StreamApp::Send(int side, const std::string& name, const std::string& rest,
                     bool* gone) {
  Reply r;
  if (!w_->Do(side, name + " " + std::to_string(w_->now()) + " " + rest, &r)) {
    return false;  // the world records the dead peer
  }
  if (r.rc == TPP_LINK_OK) {
    return true;
  }
  if (r.rc == TPP_LINK_E_NOT_FOUND && gone != nullptr) {
    *gone = true;
  } else if (r.rc != TPP_LINK_E_WOULD_BLOCK && r.rc != TPP_LINK_E_NOT_OPEN) {
    Fail(name + " " + rest.substr(0, 40) + " answered rc " + std::to_string(r.rc));
  }
  return false;
}

/// Hands a line of a peer to the handler of its kind; any other kind fails the run.
void StreamApp::OnEvent(const Seen& e) {
  const std::string& what = e.w[0];
  if (what == "request") {
    Request(e.side, e.w);
  } else if (what == "item") {
    Item(e.side, e.w);
  } else if (what == "ritem") {
    Ritem(e.side, e.w);
  } else if (what == "result") {
    Result(e.side, e.w);
  } else if (what == "event") {
    Event(e.side, e.w);
  } else {
    Fail("a line outside the run: " + what);
  }
}

/// Sends what call c can send now: its request items and their end, its reply items and
/// its reply. @return how many commands the link took
std::uint32_t StreamApp::Drive(Call* c) {
  std::uint32_t n = 0;
  const std::string tag = std::to_string(c->serial);
  const int callee = 1 - c->caller;
  if (c->shape != 1U && !c->gone_caller) {
    while (c->sent < c->n &&
           Send(c->caller, "item", tag + " " + ItemText(c->serial, c->sent + 1U),
                &c->gone_caller)) {
      ++c->sent, ++n;
    }
    if (c->sent == c->n && !c->ended && Send(c->caller, "end", tag, &c->gone_caller)) {
      c->ended = true, ++n;
    }
  }
  if (c->call_id == 0U || c->replied || c->gone_callee) {
    return n;
  }
  const std::string id = std::to_string(c->call_id);
  const std::uint32_t due =
      c->shape == 1U
          ? c->n
          : c->got;  // count: all its items; both: the echo of each item that arrived
  while (c->shape != 0U && c->rsent < due &&
         Send(callee, "ritem", id + " " + ItemText(c->serial, c->rsent + 1U),
              &c->gone_callee)) {
    ++c->rsent, ++n;
  }
  const bool finished =
      c->shape == 0U ? c->req_end : (c->shape == 1U || c->req_end) && c->rsent == c->n;
  if (finished && !c->gone_callee &&
      Send(callee, "reply",
           id + " 0 " + (c->shape == 0U ? ItemText(c->serial, c->got) : "-"),
           &c->gone_callee)) {
    c->replied = true, ++n;
  }
  return n;
}

/// Starts the calls of the round when both sessions are open and drives the others.
/// @return how many commands the link took
std::uint32_t StreamApp::Offer() {
  std::uint32_t n = 0;
  for (Call* c : cur_) {
    if (c == nullptr || c->done || !fail.empty()) {
      continue;
    }
    if (!c->started) {
      if (!w_->open(0) || !w_->open(1)) {
        continue;
      }
      const std::string request = c->shape == 1U ? ItemText(c->serial, c->n) : "-";
      if (!Send(c->caller, "call",
                std::to_string(1U + c->shape) + " " +
                    std::to_string(kFirstId + c->shape) + " " +
                    std::to_string(kDeadlineMs) + " " + std::to_string(c->serial) + " " +
                    request,
                nullptr)) {
        continue;
      }
      c->started = true, c->start = w_->now(), c->lost_then = w_->lost[0] + w_->lost[1];
      ++tally.calls, ++n;
    } else {
      n += Drive(c);
      if (w_->now() > c->start + kDeadlineMs + kStuckMarginMs) {
        Fail("call " + std::to_string(c->serial) +
             " is stuck: no result after its deadline");
      }
    }
  }
  return n;
}

}  // namespace tpp_interop
