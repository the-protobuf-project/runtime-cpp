// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/scenarios/scenarios_shapes.cc The four method shapes of
 * spec.md section 7.7, one scenario each; see script.h. @ingroup link_tests */
#include <string>
#include <vector>

#include "link/tests/interop/rig/script.h"

namespace tpp_interop {
namespace {
/// Single request, single reply: no item, no END.
void Unary(Script& s) {
  const std::uint32_t call = s.Call(kTag, 60000, "aa");
  if (call == 0U) {
    return;
  }
  FinishCall(s, call, "bb", "0 bb");
  s.Expect(s.Count(s.callee, "item ") + s.Count(s.caller, "ritem ") +
                   s.Count(s.callee, "event REQUEST_END") ==
               0,
           "a stream line in a unary call");
}

/// Request stream, single reply: every request message an ITEM, then END; the REPLY
/// carries the response.
void RequestStream(Script& s) {
  const std::uint32_t call = s.Call(kTag, 60000, "-");
  if (call == 0U) {
    return;
  }
  for (std::uint32_t n = 1; n <= 5; ++n) {
    PushItem(s, call, n);
  }
  s.Expect(s.Retry(s.caller, "end", std::to_string(kTag)) == 0, "end was refused");
  s.Expect(s.Until([&] { return s.Count(s.callee, "event REQUEST_END") == 1; }),
           "no REQUEST_END");
  s.Expect(s.Count(s.callee, "event REQUEST_END " + std::to_string(call)) == 1,
           "REQUEST_END names another call");
  s.Expect(s.Lines(s.callee, "item") == ExpectedLines("item", std::to_string(call), 5),
           "the items are not 1..5 in order");
  FinishCall(s, call, "beef", "0 beef");
}

/// Single request, reply stream: every reply message an RITEM, no END; the REPLY has no
/// payload when its status is 0.
void ReplyStream(Script& s) {
  const std::uint32_t call = s.Call(kTag, 60000, "aa");
  if (call == 0U) {
    return;
  }
  for (std::uint32_t n = 1; n <= 5; ++n) {
    PullItem(s, call, n);
  }
  s.Expect(s.Lines(s.caller, "ritem") == ExpectedLines("ritem", std::to_string(kTag), 5),
           "the ritems are not 1..5 in order");
  FinishCall(s, call, "-", "0 -");
  s.Expect(s.Count(s.callee, "item ") + s.Count(s.callee, "event REQUEST_END") == 0,
           "a request-stream line in a reply-stream call");
}

/// Both streams: items and ritems alternate, END, then the REPLY without payload.
void BothStreams(Script& s) {
  const std::uint32_t call = s.Call(kTag, 60000, "-");
  if (call == 0U) {
    return;
  }
  for (std::uint32_t n = 1; n <= 4; ++n) {
    PushItem(s, call, n);
    PullItem(s, call, n);
  }
  s.Expect(s.Retry(s.caller, "end", std::to_string(kTag)) == 0, "end was refused");
  s.Expect(s.Until([&] { return s.Count(s.callee, "event REQUEST_END") == 1; }),
           "no REQUEST_END");
  s.Expect(s.Lines(s.callee, "item") == ExpectedLines("item", std::to_string(call), 4),
           "the items are not 1..4 in order");
  s.Expect(s.Lines(s.caller, "ritem") == ExpectedLines("ritem", std::to_string(kTag), 4),
           "the ritems are not 1..4 in order");
  FinishCall(s, call, "-", "0 -");
}
}  // namespace

/// Adds the scenarios of the four shapes of a call: unary, request stream, reply stream
/// and both.
void AddShapeScenarios(std::vector<Scenario>* out) {
  out->push_back({"unary", 4, 4, false, &Unary});
  out->push_back({"request-stream", 4, 4, false, &RequestStream});
  out->push_back({"reply-stream", 4, 4, false, &ReplyStream});
  out->push_back({"both-streams", 4, 4, false, &BothStreams});
}

}  // namespace tpp_interop
