// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/trace/log.h What a trace hook saw: the events as they came, and a way
 * to read each as the line of the Go and Kotlin tests (code, side, channel, kind, call
 * id, seq, status, size, aux). @ingroup link_tests */
#ifndef TPP_TESTS_TRACE_LOG_H_
#define TPP_TESTS_TRACE_LOG_H_

#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "tpp/link.h"

namespace tpp_test {

/// What a hook saw: the events as they came, and a way to read them as text.
struct Log {
  std::vector<tpp_link_trace> ev;  ///< The events, in order.
  /// Run inside the hook, when set (what a test does there).
  std::function<void(const tpp_link_trace&)> inside;
  /// The hook for tpp_link_config.on_trace; user is the Log.
  static void Hook(void* u, const tpp_link_trace* e) {
    Log& l = *static_cast<Log*>(u);
    l.ev.push_back(*e);
    if (l.inside) {
      l.inside(*e);
    }
  }
  /// The name of a code.
  static const char* Name(std::uint32_t c) {
    static const char* const k[] = {
        "?",       "SESSION_OPEN", "SESSION_LOST",  "START",       "FIRST_OUT",    "RETX",
        "ACKED",   "IN",           "HANDLER_BEGIN", "HANDLER_END", "REPLY_QUEUED", "DONE",
        "PKT_OUT", "PKT_IN",       "PKT_DROP"};
    return c < 15 ? k[c] : "?";
  }
  /// One event as the text the runtimes compare.
  static std::string Line(const tpp_link_trace& e) {
    char b[160];
    std::snprintf(b, sizeof b, "%s s%u ch%u k%u c%u q%u st%u sz%u aux%u", Name(e.code),
                  e.side, e.channel, e.kind, e.call_id, e.seq, e.status, e.size, e.aux);
    return b;
  }
  /// Every event as a line, or as its code name when codes is true.
  std::vector<std::string> Lines(bool codes = false) const {
    std::vector<std::string> o;
    for (const tpp_link_trace& e : ev) {
      o.push_back(codes ? Name(e.code) : Line(e));
    }
    return o;
  }
};

}  // namespace tpp_test

#endif  // TPP_TESTS_TRACE_LOG_H_
