// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/scenarios/scenario_util.cc What the scenarios have in common:
 * the items of a call, pushed and pulled, and the end of a call; see script.h.
 * @ingroup link_tests */
#include <string>
#include <vector>

#include "link/tests/interop/rig/script.h"

namespace tpp_interop {

/// The lines "WORD PREFIX HEX(n)" for n = 1..count, in order.
std::vector<std::string> ExpectedLines(const std::string& word, const std::string& who,
                                       std::uint32_t count) {
  std::vector<std::string> v;
  const std::string head = word + " " + who + " ";
  for (std::uint32_t n = 1; n <= count; ++n) {
    v.push_back(head + ItemHex(n));
  }
  return v;
}

/// Sends the item n of the request stream, waits until the callee has it and takes it.
void PushItem(Script& s, std::uint32_t call, std::uint32_t n) {
  s.Expect(s.Retry(s.caller, "item", std::to_string(kTag) + " " + ItemHex(n)) == 0,
           "item " + std::to_string(n) + " was refused");
  s.Expect(s.Until([&] { return s.Count(s.callee, "item ") >= n; }),
           "item " + std::to_string(n) + " did not arrive");
  s.Expect(s.Cmd(s.callee, "consume", "callee " + std::to_string(call) + " 1") == 0,
           "consume at the callee was refused");
}

/// Sends the item n of the reply stream, waits until the caller has it and takes it.
void PullItem(Script& s, std::uint32_t call, std::uint32_t n) {
  s.Expect(s.Retry(s.callee, "ritem", std::to_string(call) + " " + ItemHex(n)) == 0,
           "ritem " + std::to_string(n) + " was refused");
  s.Expect(s.Until([&] { return s.Count(s.caller, "ritem ") >= n; }),
           "ritem " + std::to_string(n) + " did not arrive");
  s.Expect(s.Cmd(s.caller, "consume", "caller " + std::to_string(kTag) + " 1") == 0,
           "consume at the caller was refused");
}

/// Ends the call with the reply and checks the result line at the caller.
void FinishCall(Script& s, std::uint32_t call, const std::string& hex,
                const std::string& want) {
  s.Expect(s.Cmd(s.callee, "reply", std::to_string(call) + " 0 " + hex) == 0,
           "the reply was refused");
  s.Expect(s.Until([&] { return s.Count(s.caller, "result ") == 1; }), "no result");
  s.Expect(s.Lines(s.caller, "result") ==
               std::vector<std::string>{"result " + std::to_string(kTag) + " " + want},
           "the result is not " + want);
}

}  // namespace tpp_interop
