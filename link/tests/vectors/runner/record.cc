// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/record.cc record.cc: the text of records and failures.
 * @ingroup link_tests */
#include "link/tests/vectors/runner/record.h"

#include "link/tests/vectors/parser/names.h"

namespace linkvec {

/// The record in the words of a "got" step, for example "message ch=1 id=33 ack=0
/// payload=0102".
std::string Record::Describe() const {
  const std::string pl = " payload=" + ToHex(payload);
  switch (kind) {
    case Kind::kMessage:
      return "message ch=" + std::to_string(channel) + " id=" + std::to_string(id) +
             " ack=" + std::to_string(ack) + pl;
    case Kind::kRequest:
      return "request ch=" + std::to_string(channel) + " id=" + std::to_string(id) +
             " call=" + std::to_string(call) + " deadline=" + std::to_string(deadline) +
             pl;
    case Kind::kResult:
      return "result call=" + std::to_string(call) + " status=" + std::to_string(status) +
             pl;
    case Kind::kEvent:
      return "event " + EventName(code) + " arg=" + EventArgText(code, arg) +
             (code == TPP_LINK_EV_STREAM_FAILED ? " status=" + std::to_string(arg2) : "");
    case Kind::kItem:
      return "item call=" + std::to_string(call) + pl;
    case Kind::kRitem:
      return "ritem call=" + std::to_string(call) + pl;
  }
  return "?";
}

/// The failure on one line: "file:line: case NAME: [macro NAME run at line N: ] step:
/// message".
std::string Failure::Format() const {
  std::string s = file + ":" + std::to_string(line) + ": case " + name + ": ";
  if (!via.empty()) {
    s += via + ": ";
  }
  if (!step.empty()) {
    s += "'" + step.substr(0, 100) + (step.size() > 100 ? "...'" : "'") + ": ";
  }
  return s + message;
}

}  // namespace linkvec
