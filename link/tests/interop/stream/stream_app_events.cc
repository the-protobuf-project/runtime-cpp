// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/stream/stream_app_events.cc The handlers of the peer lines of
 * the streaming run (requests, items, results, events); see stream_app.h and
 * docs/interop.md section 8.5. @ingroup link_tests */
#include "link/tests/interop/stream/stream_app.h"
#include "link/tests/interop/stream/stream_app_util.h"
#include "link/tests/interop/stream/stream_items.h"

namespace tpp_interop {
using namespace stream_app;  // NOLINT(google-build-using-namespace): the shared constants
                             // of the run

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
    return Fail("item out of order or repeated: call " + w[1] + " wants " +
                std::to_string(c->got + 1U) + ", got " + std::to_string(id.n));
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
    return Fail("ritem out of order or repeated: call " + w[1] + " wants " +
                std::to_string(c->rgot + 1U) + ", got " + std::to_string(id.n));
  }
  ++c->rgot, ++tally.rep_items;
  if (!Send(side, "consume", "caller " + w[1] + " 1", nullptr)) {
    Fail("consume of an ritem was refused");
  }
}

/// Ends the call of a result at the caller side and counts its status, checking that an
/// OK one has all its items.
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
    const bool whole =
        c->shape == 0U ? c->ended && c->got == c->n && w[3] == ItemText(c->serial, c->n)
                       : c->rgot == c->n && w[3] == "-" &&
                             (c->shape == 1U || (c->ended && c->got == c->n));
    if (!whole) {
      Fail(name + " ended OK before its items were all there: sent " +
           std::to_string(c->sent) + ", received " + std::to_string(c->got) +
           ", replied " + std::to_string(c->rgot) + " of " + std::to_string(c->n));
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
    ++tally.busy;  // the peer stayed BUSY for nine sends of one message (spec.md
                   // section 6.6)
  } else {
    Fail(name + " ended with status " + w[2] + ", which the run does not accept");
  }
}

/// Follows an event of side: a lost session, the end of a request stream, a failed stream
/// (replied with its status), a cancel or an expiry.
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
  if (name != "OPEN" && name != "LOST" && name != "CAN_SEND" && name != "REQUEST_END" &&
      name != "STREAM_FAILED" && name != "CALL_CANCELLED" && name != "CALL_EXPIRED") {
    Fail("an event outside the run: " + name);
  }
}

}  // namespace tpp_interop
