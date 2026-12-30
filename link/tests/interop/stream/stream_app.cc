// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/interop/stream/stream_app.cc The application of the streaming run; see stream_app.h and docs/interop.md section 8.5. @ingroup link_tests */
#include "link/tests/interop/stream/stream_app.h"

#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/stream/stream_items.h"

namespace tpp_interop {
namespace {
/// The deadline of every call (virtual ms), and how much longer than that a call may stay open before the run calls it stuck.
constexpr std::uint32_t kDeadlineMs = 1500000, kStuckMarginMs = 20000;
/// The first call id of the methods: id 32 + shape on channel 1 + shape (each shape has a channel of its own, so that a stream never waits for the position of another).
constexpr std::uint32_t kFirstId = 32;
/// The call statuses of spec.md section 7.5 that the run accepts by name, besides OK.
constexpr std::uint32_t kDeadlineExceeded = 4, kResourceExhausted = 8, kUnavailable = 14;

/// A number out of a word, 0 when it is none.
std::uint32_t Num(const std::string& s) {
  std::uint64_t v = 0;
  return ParseU64(s, &v) ? static_cast<std::uint32_t>(v) : 0U;
}
}  // namespace

/// Keeps what, with the time, as the failure of the run when nothing failed before.
void StreamApp::Fail(const std::string& what) {
  if (fail.empty()) {
    fail = what + " (at " + std::to_string(w_->now() - kStart) + " ms)";
  }
}

/// Starts a round: one new call of each of the three shapes, its item count around the mean, the caller side changing each round.
void StreamApp::NextRound() {
  for (std::uint32_t k = 0; k < 3; ++k) {
    Call c;
    c.serial = ++serial_, c.shape = k, c.n = mean_ * 7U / 10U + (round_ * 211U + k * 97U) % (mean_ * 6U / 10U + 1U), c.caller = static_cast<int>(round_ & 1U);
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

/// Sends command name with the time and rest to side. @param gone set when the link answers NOT_FOUND (the call is gone) @return true when the link took it; would-block and not-open are quiet, other refusals fail the run
bool StreamApp::Send(int side, const std::string& name, const std::string& rest, bool* gone) {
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

/// Takes a request at side as the call of its shape that is open, and checks its payload.
void StreamApp::Request(int side, const std::vector<std::string>& w) {
  const std::uint32_t shape = Num(w[3]) - kFirstId;
  Call* c = shape < 3U ? cur_[shape] : nullptr;
  if (c == nullptr || c->done || !c->started || c->caller == side || c->call_id != 0U) {
    return Fail("a request that no open call explains: " + w[1] + " id " + w[3]);
  }
  c->call_id = Num(w[1]), served_[side][c->call_id] = c;
  if (shape == 1U && w[5] != ItemText(c->serial, c->n)) {
    Fail("the request of the reply-stream call is not (serial, n)");
  }
  if (shape != 1U && w[5] != "-") {
    Fail("the request of a request-stream call has a payload");
  }
}

/// Takes a request item at the callee side: in order and of its call; then consumes it.
void StreamApp::Item(int side, const std::vector<std::string>& w) {
  Call* c = Served(side, Num(w[1]));
  std::vector<std::uint8_t> b;
  ItemId id;
  if (c == nullptr || c->shape == 1U || c->req_end) {
    return Fail("an item of a call that takes none: call " + w[1]);
  }
  if (!FromHex(w[2], &b) || !ReadItem(b, &id) || id.serial != c->serial) {
    return Fail("an item with wrong bytes in call " + w[1]);
  }
  if (id.n != c->got + 1U) {
    return Fail("item out of order or repeated: call " + w[1] + " wants " + std::to_string(c->got + 1U) + ", got " + std::to_string(id.n));
  }
  ++c->got, ++tally.req_items;
  if (!Send(side, "consume", "callee " + w[1] + " 1", nullptr)) {
    Fail("consume of an item was refused");
  }
}

/// Takes a reply item at the caller side: in order and of its call; then consumes it.
void StreamApp::Ritem(int side, const std::vector<std::string>& w) {
  const std::uint32_t tag = Num(w[1]);
  Call* c = tag >= 1U && tag <= calls_.size() ? &calls_[tag - 1U] : nullptr;
  std::vector<std::uint8_t> b;
  ItemId id;
  if (c == nullptr || c->caller != side || c->shape == 0U || c->done) {
    return Fail("an ritem of a call that takes none: tag " + w[1]);
  }
  if (!FromHex(w[2], &b) || !ReadItem(b, &id) || id.serial != c->serial) {
    return Fail("an ritem with wrong bytes in call " + w[1]);
  }
  if (id.n != c->rgot + 1U) {
    return Fail("ritem out of order or repeated: call " + w[1] + " wants " + std::to_string(c->rgot + 1U) + ", got " + std::to_string(id.n));
  }
  ++c->rgot, ++tally.rep_items;
  if (!Send(side, "consume", "caller " + w[1] + " 1", nullptr)) {
    Fail("consume of an ritem was refused");
  }
}

/// Ends the call of a result at the caller side and counts its status, checking that an OK one has all its items.
void StreamApp::Result(int side, const std::vector<std::string>& w) {
  const std::uint32_t tag = Num(w[1]), status = Num(w[2]);
  Call* c = tag >= 1U && tag <= calls_.size() ? &calls_[tag - 1U] : nullptr;
  if (c == nullptr || c->caller != side || c->done) {
    return Fail("a result that no open call explains: tag " + w[1]);
  }
  c->done = true;
  served_[1 - side].erase(c->call_id);
  const std::string name = "call " + w[1] + " (shape " + std::to_string(c->shape) + ")";
  if (status == 0U) {
    const bool whole = c->shape == 0U ? c->ended && c->got == c->n && w[3] == ItemText(c->serial, c->n)
                                      : c->rgot == c->n && w[3] == "-" && (c->shape == 1U || (c->ended && c->got == c->n));
    if (!whole) {
      Fail(name + " ended OK before its items were all there: sent " + std::to_string(c->sent) + ", received " + std::to_string(c->got) + ", replied " +
           std::to_string(c->rgot) + " of " + std::to_string(c->n));
    }
    ++tally.ok;
  } else if (status == kUnavailable) {
    if (w_->lost[0] + w_->lost[1] <= c->lost_then) {
      Fail(name + " ended UNAVAILABLE with no session lost");
    }
    ++tally.unavailable;
  } else if (status == kDeadlineExceeded) {
    if (w_->now() < c->start + kDeadlineMs) {
      Fail(name + " ended DEADLINE_EXCEEDED before its deadline");
    }
    ++tally.deadline;
  } else if (status == kResourceExhausted) {
    ++tally.busy;  // the peer stayed BUSY for nine sends of one message (spec.md section 6.6)
  } else {
    Fail(name + " ended with status " + w[2] + ", which the run does not accept");
  }
}

/// Follows an event of side: a lost session, the end of a request stream, a failed stream (replied with its status), a cancel or an expiry.
void StreamApp::Event(int side, const std::vector<std::string>& w) {
  const std::string& name = w[1];
  Call* c = w.size() > 2U ? Served(side, Num(w[2])) : nullptr;
  if (name == "LOST") {
    served_[side].clear();  // the call ids of a lost session are void
  }
  if (name == "REQUEST_END" && (c == nullptr || c->shape == 1U || c->got != c->n)) {
    Fail("REQUEST_END of a call that is not complete: call " + w[2]);
  }
  if (name == "REQUEST_END" && c != nullptr) {
    c->req_end = true;
  }
  if (name == "STREAM_FAILED" && c != nullptr) {
    ++tally.stream_failed, c->replied = true;
    if (!Send(side, "reply", w[2] + " " + w[3] + " -", &c->gone_callee)) {
      Fail("the reply with the failed status was refused");
    }
  }
  if ((name == "CALL_CANCELLED" || name == "CALL_EXPIRED") && c != nullptr) {
    c->gone_callee = true, served_[side].erase(Num(w[2]));
  }
  if (name != "OPEN" && name != "LOST" && name != "CAN_SEND" && name != "REQUEST_END" && name != "STREAM_FAILED" && name != "CALL_CANCELLED" &&
      name != "CALL_EXPIRED") {
    Fail("an event outside the run: " + name);
  }
}

/// Sends what call c can send now: its request items and their end, its reply items and its reply. @return how many commands the link took
std::uint32_t StreamApp::Drive(Call* c) {
  std::uint32_t n = 0;
  const std::string tag = std::to_string(c->serial);
  const int callee = 1 - c->caller;
  if (c->shape != 1U && !c->gone_caller) {
    while (c->sent < c->n && Send(c->caller, "item", tag + " " + ItemText(c->serial, c->sent + 1U), &c->gone_caller)) {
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
  const std::uint32_t due = c->shape == 1U ? c->n : c->got;  // count: all its items; both: the echo of each item that arrived
  while (c->shape != 0U && c->rsent < due && Send(callee, "ritem", id + " " + ItemText(c->serial, c->rsent + 1U), &c->gone_callee)) {
    ++c->rsent, ++n;
  }
  const bool finished = c->shape == 0U ? c->req_end : (c->shape == 1U || c->req_end) && c->rsent == c->n;
  if (finished && !c->gone_callee && Send(callee, "reply", id + " 0 " + (c->shape == 0U ? ItemText(c->serial, c->got) : "-"), &c->gone_callee)) {
    c->replied = true, ++n;
  }
  return n;
}

/// Starts the calls of the round when both sessions are open and drives the others. @return how many commands the link took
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
                std::to_string(1U + c->shape) + " " + std::to_string(kFirstId + c->shape) + " " + std::to_string(kDeadlineMs) + " " +
                    std::to_string(c->serial) + " " + request,
                nullptr)) {
        continue;
      }
      c->started = true, c->start = w_->now(), c->lost_then = w_->lost[0] + w_->lost[1];
      ++tally.calls, ++n;
    } else {
      n += Drive(c);
      if (w_->now() > c->start + kDeadlineMs + kStuckMarginMs) {
        Fail("call " + std::to_string(c->serial) + " is stuck: no result after its deadline");
      }
    }
  }
  return n;
}

}  // namespace tpp_interop
