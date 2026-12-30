// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/runner_check.cc runner_check.cc: the steps that check:
 * got, state, count, deadline. They read the core and never change it.
 * @ingroup link_tests */
#include <string>

#include "link/tests/vectors/parser/bytes.h"
#include "link/tests/vectors/parser/names.h"
#include "link/tests/vectors/runner/runner.h"

namespace linkvec {
namespace {

/// The text of a mismatch of key.
std::string Diff(const char* key, const std::string& expected,
                 const std::string& actual) {
  return std::string(key) + ": expected " + expected + ", actual " + actual;
}

/// v as text.
std::string Num(std::uint64_t v) {
  return std::to_string(v);
}

}  // namespace

/// Runs a step that checks: got, state, count, deadline.
void Runner::Check(const Step& s) {
  switch (s.op) {
    case Op::kState: {
      std::uint32_t want = 0;
      (void)LookupState(s.pos, &want);
      const std::uint32_t got = tpp_link_get_state(link_);
      if (got != want) {
        Fail(Diff("state", s.pos, StateName(got)));
      }
      return;
    }
    case Op::kDeadline: {
      const std::uint64_t got = tpp_link_next_deadline(link_);
      std::uint64_t want = TPP_LINK_NO_DEADLINE;
      if (s.pos != "-") {
        (void)ParseDec(s.pos, &want);
      }
      if (got != want) {
        Fail("deadline: expected " +
             (want == TPP_LINK_NO_DEADLINE ? std::string("-") : Num(want)) + ", actual " +
             (got == TPP_LINK_NO_DEADLINE ? std::string("- (none)") : Num(got)));
      }
      return;
    }
    case Op::kCount:
      CheckCount(s);
      return;
    default:
      CheckGot(s);
      return;
  }
}

/// The count step: compares the counters written with those of the core.
void Runner::CheckCount(const Step& s) {
  tpp_link_counters c = {};
  c.struct_size = sizeof c;
  c.abi_version = TPP_LINK_ABI_VERSION;
  if (!Expect(tpp_link_get_counters(link_, &c), TPP_LINK_OK, "tpp_link_get_counters")) {
    return;
  }
  tpp_link_security_counters sc = {};
  std::vector<std::string> diffs;
  for (const Arg& a : s.args) {
    const CounterRef* ref = FindCounter(a.key);
    std::uint64_t want = 0;
    (void)ParseDec(a.value, &want);
    if (ref != nullptr &&
        ref->field == nullptr) {  // one of the four of a build with security
      SecCounters read;           // an off side counts none of the four: they read 0
      if (sec_ != nullptr && !sec_->Counters(link_, &read)) {
        diffs.push_back("count " + a.key + ": this build has no such counter");
        continue;
      }
      sc.plain = read.plain, sc.no_keys = read.no_keys, sc.replay = read.replay,
      sc.auth = read.auth;
      const std::uint32_t got =
          ref->sec_field == &tpp_link_security_counters::plain     ? sc.plain
          : ref->sec_field == &tpp_link_security_counters::no_keys ? sc.no_keys
          : ref->sec_field == &tpp_link_security_counters::replay  ? sc.replay
                                                                   : sc.auth;
      if (got != want) {
        diffs.push_back(Diff(("count " + a.key).c_str(), a.value, Num(got)));
      }
    } else if (ref != nullptr && c.*(ref->field) != want) {
      diffs.push_back(Diff(("count " + a.key).c_str(), a.value, Num(c.*(ref->field))));
    }
  }
  if (diffs.empty()) {
    return;
  }
  std::string msg;
  for (const std::string& d : diffs) {
    msg += (msg.empty() ? "" : "; ") + d;
  }
  std::size_t n = 0;
  const CounterRef* all = AllCounters(&n);
  std::string nonzero;
  for (std::size_t i = 0; i < n; ++i) {
    if (c.*(all[i].field) != 0) {
      nonzero += (nonzero.empty() ? "" : " ") + std::string(all[i].name) + "=" +
                 Num(c.*(all[i].field));
    }
  }
  Fail(msg + " (counters not zero: " + (nonzero.empty() ? "none" : nonzero) + ")");
}

/// Compares a recorded event with a "got event" step; differences go to *diffs.
void Runner::CheckEvent(const Step& s, const Record& r, std::vector<std::string>* diffs) {
  std::uint32_t want = 0;
  (void)LookupEvent(s.pos, &want);
  if (r.code != want) {
    diffs->push_back(Diff("event", s.pos, EventName(r.code)));
    return;
  }
  const std::string* arg = s.Find("arg");
  std::int32_t want_arg = 0;
  if (arg != nullptr && LookupEventArg(s.pos, *arg, &want_arg) && want_arg != r.arg) {
    diffs->push_back(Diff("arg", *arg, EventArgText(r.code, r.arg)));
  }
  if (s.Find("status") != nullptr &&
      s.Num("status") != static_cast<std::uint64_t>(r.arg2)) {
    diffs->push_back(
        Diff("status", *s.Find("status"), Num(static_cast<std::uint32_t>(r.arg2))));
  }
}

/// The got steps: pops the oldest record and compares the keys written.
void Runner::CheckGot(const Step& s) {
  if (records_.empty()) {
    Fail("expected a callback, but none was recorded");
    return;
  }
  const Record r = records_.front();
  records_.pop_front();
  const Record::Kind kind = s.op == Op::kGotMessage   ? Record::Kind::kMessage
                            : s.op == Op::kGotRequest ? Record::Kind::kRequest
                            : s.op == Op::kGotResult  ? Record::Kind::kResult
                            : s.op == Op::kGotItem    ? Record::Kind::kItem
                            : s.op == Op::kGotRitem   ? Record::Kind::kRitem
                                                      : Record::Kind::kEvent;
  std::vector<std::string> diffs;
  if (r.kind != kind) {
    diffs.push_back("the oldest recorded callback is another kind");
  } else if (kind == Record::Kind::kEvent) {
    CheckEvent(s, r, &diffs);
  } else {
    const auto num = [&](const char* key, std::uint64_t actual) {
      const std::string* v = s.Find(key);
      if (v != nullptr && Num(s.Num(key)) != Num(actual)) {
        diffs.push_back(Diff(key, *v, Num(actual)));
      }
    };
    num("ch", r.channel);
    num("id", r.id);
    num("ack", r.ack);
    num("call", r.call);
    num("deadline", r.deadline);
    num("status", r.status);
    if (s.Find("payload") != nullptr && s.Data("payload") != r.payload) {
      diffs.push_back("payload: " + BytesMismatch(s.Data("payload"), r.payload));
    }
  }
  if (diffs.empty()) {
    return;
  }
  std::string msg;
  for (const std::string& d : diffs) {
    msg += (msg.empty() ? "" : "; ") + d;
  }
  Fail(msg + " (actual callback: " + r.Describe() + ")");
}

}  // namespace linkvec
