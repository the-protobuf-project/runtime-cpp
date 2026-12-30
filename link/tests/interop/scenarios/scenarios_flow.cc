// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/scenarios/scenarios_flow.cc Flow control (spec.md
 * section 7.7, Credit): a consumer that does not take its items holds the sender; see
 * script.h. @ingroup link_tests */
#include <string>
#include <vector>

#include "link/tests/interop/rig/script.h"

namespace tpp_interop {
namespace {
/// Window of both sides in these scenarios, and the items that the slow consumer holds.
constexpr std::uint32_t kWindow = 4;
/// V9 of the counters line: refused_busy.
constexpr unsigned kRefusedBusy = 9;

/// Which end of the call is slow: the request stream (the callee does not consume) or the
/// reply stream (the caller does not).
struct Slow {
  /// The sender and the receiver.
  int sender, receiver;
  /// True for the request stream (item, taken by the callee), false for the reply stream
  /// (ritem, taken by the caller).
  bool request;
  /// The sender's command, the first word of the receiver's lines, the side word of
  /// consume.
  const char *send, *line, *side;
  /// How the sender names the call (the tag at the caller, the call id at the callee),
  /// and how the receiver does.
  std::string SenderRef(std::uint32_t call) const {
    return request ? std::to_string(kTag) : std::to_string(call);
  }
  /// See SenderRef.
  std::string ReceiverRef(std::uint32_t call) const {
    return request ? std::to_string(call) : std::to_string(kTag);
  }
};

/// Sends the item n.
std::int32_t Offer(Script& s, const Slow& w, std::uint32_t call, std::uint32_t n) {
  return s.Cmd(w.sender, w.send, w.SenderRef(call) + " " + ItemHex(n));
}

/// Sends the item n, again while WOULD_BLOCK, and waits until the receiver has it.
void Deliver(Script& s, const Slow& w, std::uint32_t call, std::uint32_t n,
             const char* what) {
  s.Expect(s.Retry(w.sender, w.send, w.SenderRef(call) + " " + ItemHex(n)) == 0,
           std::string(what) + " was refused");
  s.Expect(s.Until([&] { return s.Count(w.receiver, std::string(w.line) + " ") >= n; }),
           std::string(what) + " did not arrive");
}

/// Takes k items at the receiver.
std::int32_t Take(Script& s, const Slow& w, std::uint32_t call, std::uint32_t k) {
  return s.Cmd(w.receiver, "consume",
               std::string(w.side) + " " + w.ReceiverRef(call) + " " + std::to_string(k));
}

/// The credit of one stream: W items are delivered, the next is WOULD_BLOCK for as long
/// as it takes (no BUSY, no repeat), one item taken is not enough (a grant is built at
/// half the window, rule 3), two are, and CAN_SEND follows; then the stream goes on to
/// its end.
void Slowly(Script& s, const Slow& w) {
  const std::uint32_t call = s.Call(kTag, 600000, "-");
  if (call == 0U) {
    return;
  }
  for (std::uint32_t n = 1; n <= kWindow; ++n) {
    Deliver(s, w, call, n, "an item inside the window");
  }
  s.Expect(Offer(s, w, call, kWindow + 1U) == -1,
           "the item beyond the window was not WOULD_BLOCK");
  s.Quiet(20000);
  s.Expect(Offer(s, w, call, kWindow + 1U) == -1,
           "the item beyond the window went after 20 s");
  s.Expect(s.Count(w.receiver, std::string(w.line) + " ") == kWindow,
           "an item arrived beyond the window");
  s.Expect(s.Counter(w.receiver, kRefusedBusy) == 0,
           "the receiver refused with BUSY: the sender sent without credit");
  s.Expect(Take(s, w, call, 1) == 0, "consume of one was refused");
  s.Quiet(1000);
  s.Expect(Offer(s, w, call, kWindow + 1U) == -1,
           "one item taken made a grant (a grant is built at half the window)");
  const std::size_t before = s.Count(w.sender, "event CAN_SEND");
  s.Expect(Take(s, w, call, 1) == 0, "consume of the second was refused");
  s.Expect(s.Until([&] { return s.Count(w.sender, "event CAN_SEND") > before; }),
           "no CAN_SEND after the grant");
  for (std::uint32_t n = kWindow + 1U; n <= kWindow + 2U; ++n) {
    Deliver(s, w, call, n, "an item after the grant");
  }
  s.Expect(Take(s, w, call, 4) == 0, "consume of the rest was refused");
  s.Expect(s.Lines(w.receiver, w.line) ==
               ExpectedLines(w.line, w.ReceiverRef(call), kWindow + 2U),
           "the items are not in order, once each");
  if (w.request) {
    s.Expect(s.Retry(s.caller, "end", std::to_string(kTag)) == 0, "end was refused");
  }
  FinishCall(s, call, "-", "0 -");
}

/// The request stream is slow: the callee does not consume.
void SlowRequest(Script& s) {
  Slowly(s, Slow{s.caller, s.callee, true, "item", "item", "callee"});
}

/// The reply stream is slow: the caller does not consume.
void SlowReply(Script& s) {
  Slowly(s, Slow{s.callee, s.caller, false, "ritem", "ritem", "caller"});
}
}  // namespace

/// Adds the scenarios of a slow consumer of request and of reply items.
void AddFlowScenarios(std::vector<Scenario>* out) {
  out->push_back({"slow-consumer-request", kWindow, kWindow, false, &SlowRequest});
  out->push_back({"slow-consumer-reply", kWindow, kWindow, false, &SlowReply});
}

}  // namespace tpp_interop
