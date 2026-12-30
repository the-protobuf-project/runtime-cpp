// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/scenarios/scenarios_end.cc Ending a call early (spec.md
 * sections 7.4 and 7.7): cancel from either side, the deadline, and a peer with stream
 * window 0; see script.h. @ingroup link_tests */
#include <string>
#include <vector>

#include "link/tests/interop/rig/script.h"

namespace tpp_interop {
namespace {
/// V2 of the counters line: packets_out.
constexpr unsigned kPacketsOut = 2;
/// The delay of every unit on the latency link, ms.
constexpr std::uint64_t kLatency = 50;

/// After the end of a call neither side may use it: item and end at the caller, ritem and
/// reply and consume at the callee are NOT_FOUND (-10).
void ExpectGone(Script& s, std::uint32_t call) {
  const std::string tag = std::to_string(kTag), id = std::to_string(call);
  s.Expect(s.Cmd(s.caller, "item", tag + " aa") == -10,
           "item after the end of the call was not NOT_FOUND");
  s.Expect(s.Cmd(s.caller, "end", tag) == -10,
           "end after the end of the call was not NOT_FOUND");
  s.Expect(s.Cmd(s.callee, "ritem", id + " aa") == -10,
           "ritem after the end of the call was not NOT_FOUND");
  s.Expect(s.Cmd(s.callee, "reply", id + " 0 -") == -10,
           "reply after the end of the call was not NOT_FOUND");
}

/// Sends items 1 and 2 (taken), then item 3, and lets its unit leave: it is in flight on
/// the latency link.
void SendTwoAndOneInFlight(Script& s, std::uint32_t call) {
  PushItem(s, call, 1);
  PushItem(s, call, 2);
  s.Expect(s.Retry(s.caller, "item", std::to_string(kTag) + " " + ItemHex(3)) == 0,
           "item 3 was refused");
  s.Quiet(0);
}

/// The caller cancels with an item in flight: its result is CANCELLED at once, the callee
/// is told, the items that arrived are a prefix.
void CancelByCaller(Script& s) {
  const std::uint32_t call = s.Call(kTag, 60000, "-");
  if (call == 0U) {
    return;
  }
  SendTwoAndOneInFlight(s, call);
  s.Expect(s.Cmd(s.caller, "cancel", std::to_string(kTag)) == 0, "cancel was refused");
  s.Expect(s.Lines(s.caller, "result") ==
               std::vector<std::string>{"result " + std::to_string(kTag) + " 1 -"},
           "no CANCELLED result at once");
  s.Quiet(3000);
  s.Expect(s.Count(s.callee, "event CALL_CANCELLED " + std::to_string(call)) == 1,
           "the callee was not told of the cancel");
  const std::vector<std::string> items = s.Lines(s.callee, "item");
  s.Expect(items == ExpectedLines("item", std::to_string(call),
                                  static_cast<std::uint32_t>(items.size())) &&
               items.size() >= 2U && items.size() <= 3U,
           "the items are not a prefix 1..3");
  ExpectGone(s, call);
}

/// The callee ends the call with CANCELLED while item 3 is in flight: the reply is an
/// acknowledged message and waits for the position of its channel (it is retried), the
/// caller's result is CANCELLED, and nothing more is accepted.
void CancelByCallee(Script& s) {
  const std::uint32_t call = s.Call(kTag, 60000, "-");
  if (call == 0U) {
    return;
  }
  PullItem(s, call, 1);
  SendTwoAndOneInFlight(s, call);
  s.Expect(s.Retry(s.callee, "reply", std::to_string(call) + " 1 -") == 0,
           "the reply with CANCELLED was refused");
  s.Quiet(3000);
  s.Expect(s.Lines(s.caller, "result") ==
               std::vector<std::string>{"result " + std::to_string(kTag) + " 1 -"},
           "the result is not CANCELLED");
  ExpectGone(s, call);
}

/// The deadline of the call passes with items taken and no reply: DEADLINE_EXCEEDED at
/// the caller on time, CALL_EXPIRED at the callee.
void Deadline(Script& s) {
  constexpr std::uint32_t kDeadlineMs = 2000;
  const std::uint32_t call = s.Call(kTag, kDeadlineMs, "-");
  if (call == 0U) {
    return;
  }
  PushItem(s, call, 1);
  PushItem(s, call, 2);
  s.Quiet(kDeadlineMs + 1000U);
  s.Expect(s.Lines(s.caller, "result") ==
               std::vector<std::string>{"result " + std::to_string(kTag) + " 4 -"},
           "the result is not DEADLINE_EXCEEDED");
  const std::uint64_t at = s.When(s.caller, "result ");
  s.Expect(at >= s.call_time + kDeadlineMs && at <= s.call_time + kDeadlineMs + kLatency,
           "the result came at " + std::to_string(at - s.call_time) +
               " ms, not at the deadline");
  s.Expect(s.Count(s.callee, "event CALL_EXPIRED " + std::to_string(call)) == 1,
           "the callee was not told of the deadline");
  ExpectGone(s, call);
}

/// A side with stream window 0: the call is a plain call, a stream command is UNSUPPORTED
/// (-13) at once, and not one packet leaves.
void WindowZero(Script& s) {
  const std::uint32_t call = s.Call(kTag, 60000, "-");
  if (call == 0U) {
    return;
  }
  s.Quiet(2000);
  const std::uint64_t out[2] = {s.Counter(0, kPacketsOut), s.Counter(1, kPacketsOut)};
  s.Expect(s.Cmd(s.caller, "item", std::to_string(kTag) + " " + ItemHex(1)) == -13,
           "item was not UNSUPPORTED");
  s.Expect(s.Cmd(s.caller, "end", std::to_string(kTag)) == -13,
           "end was not UNSUPPORTED");
  s.Expect(s.Cmd(s.callee, "ritem", std::to_string(call) + " " + ItemHex(1)) == -13,
           "ritem was not UNSUPPORTED");
  s.Quiet(2000);
  s.Expect(s.Counter(0, kPacketsOut) == out[0] && s.Counter(1, kPacketsOut) == out[1],
           "a packet was sent after the refused commands");
  s.Expect(s.Count(s.callee, "item ") + s.Count(s.caller, "ritem ") +
                   s.Count(s.callee, "event REQUEST_END") ==
               0,
           "a stream line arrived");
  FinishCall(s, call, "bb", "0 bb");
}
}  // namespace

/// Adds the scenarios of how a call ends: cancels, a deadline and windows of zero.
void AddEndScenarios(std::vector<Scenario>* out) {
  out->push_back({"cancel-caller", 4, 4, true, &CancelByCaller});
  out->push_back({"cancel-callee", 4, 4, true, &CancelByCallee});
  out->push_back({"deadline", 4, 4, true, &Deadline});
  out->push_back({"window-zero-caller", 0, 4, false, &WindowZero});
  out->push_back({"window-zero-callee", 4, 0, false, &WindowZero});
}

}  // namespace tpp_interop
