// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/script.cc Helpers of a scripted conversation; see
 * script.h. @ingroup link_tests */
#include "link/tests/interop/rig/script.h"

#include <climits>
#include <utility>

#include "link/tests/interop/peer/lp.h"

namespace tpp_interop {
namespace {
/// Joins the words of a line with single spaces.
std::string Join(const std::vector<std::string>& w) {
  std::string s;
  for (const std::string& x : w) {
    s += (s.empty() ? "" : " ") + x;
  }
  return s;
}
/// o with the stream windows of the two sides set from the caller's side.
RunOptions WithWindows(RunOptions o, int caller, std::uint32_t window_caller,
                       std::uint32_t window_callee) {
  o.stream_window[caller] = window_caller;
  o.stream_window[1 - caller] = window_callee;
  return o;
}
}  // namespace

/// The hex of item n of a script: the bytes n and 3n.
std::string ItemHex(std::uint32_t n) {
  const std::uint8_t b[2] = {static_cast<std::uint8_t>(n),
                             static_cast<std::uint8_t>(3U * n)};
  return ToHex(b, 2);
}

/// A script on a world of o, with caller_side as the caller and the stream windows of the
/// two sides.
Script::Script(RunOptions o, std::uint32_t window_caller, std::uint32_t window_callee,
               int caller_side)
    : caller(caller_side),
      callee(1 - caller_side),
      world(WithWindows(std::move(o), caller_side, window_caller, window_callee)) {}

/// Takes the error of a dead world as the failure of the script.
void Script::Absorb() {
  if (world.dead()) {
    Expect(false, world.error());
  }
}

/// Keeps what as the failure when cond is false and nothing failed before. @return cond
bool Script::Expect(bool cond, const std::string& what) {
  if (!cond && fail_.empty()) {
    fail_ = what;
  }
  return cond;
}

/// Starts the world and waits until both sessions are open. @return false when they do
/// not open
bool Script::Open() {
  if (!world.Start()) {
    return Absorb(), false;
  }
  return Expect(Until([this] { return world.open(0) && world.open(1); }),
                "the sessions did not open");
}

/// Starts the world without waiting for the sessions. @return false when it does not
/// start
bool Script::Start() {
  if (!world.Start()) {
    return Absorb(), false;
  }
  return true;
}

/// Sends command name with the time and rest to side. @return the rc of the peer,
/// INT32_MIN when the world died
std::int32_t Script::Cmd(int side, const std::string& name, const std::string& rest) {
  Reply r;
  if (!world.Do(
          side,
          name + " " + std::to_string(world.now()) + (rest.empty() ? "" : " " + rest),
          &r)) {
    return Absorb(), INT32_MIN;
  }
  return r.rc;
}

/// Sends the command until its rc is not -1 or the wait ends. @return the last rc
std::int32_t Script::Retry(int side, const std::string& name, const std::string& rest) {
  std::int32_t rc = -1;
  Until([&] { return (rc = Cmd(side, name, rest)) != -1; });
  return rc;
}

/// Runs the world until pred holds, for at most ms. @return whether pred holds at the end
bool Script::Until(const std::function<bool()>& pred, std::uint64_t ms) {
  const std::uint64_t limit = world.now() + ms;
  for (;;) {
    if (!world.Settle(nullptr)) {
      return Absorb(), false;
    }
    if (pred()) {
      return true;
    }
    if (!world.Advance(limit)) {
      return pred();
    }
  }
}

/// Runs the world for ms, with nothing else to do.
void Script::Quiet(std::uint64_t ms) {
  const std::uint64_t limit = world.now() + ms;
  do {
    if (!world.Settle(nullptr)) {
      return Absorb();
    }
  } while (world.Advance(limit));
  if (!world.Settle(nullptr)) {
    Absorb();
  }
}

/// The lines of side that begin with the word word, in their order.
std::vector<std::string> Script::Lines(int side, const std::string& word) const {
  std::vector<std::string> v;
  for (const Seen& e : world.log()) {
    if (e.side == side && e.w[0] == word) {
      v.push_back(Join(e.w));
    }
  }
  return v;
}

/// How many lines of side begin with prefix.
std::size_t Script::Count(int side, const std::string& prefix) const {
  std::size_t n = 0;
  for (const Seen& e : world.log()) {
    n += e.side == side && Join(e.w).compare(0, prefix.size(), prefix) == 0 ? 1U : 0U;
  }
  return n;
}

/// The time of the first line of side that begins with prefix, 0 when there is none.
std::uint64_t Script::When(int side, const std::string& prefix) const {
  for (const Seen& e : world.log()) {
    if (e.side == side && Join(e.w).compare(0, prefix.size(), prefix) == 0) {
      return e.t;
    }
  }
  return 0;
}

/// Counter v of the counters line of side (1 is the first counter), 0 when it cannot be
/// read.
std::uint64_t Script::Counter(int side, unsigned v) {
  Reply r;
  std::uint64_t n = 0;
  if (!world.Do(side, "counters", &r)) {
    return Absorb(), 0;
  }
  if (r.answer.size() > v) {
    (void)ParseU64(r.answer[v], &n);
  }
  return n;
}

/// Calls id 32 on channel 1 with hex and tag, and waits for the request at the callee.
/// @return the call id the callee sees, 0 on a failure (kept by Expect)
std::uint32_t Script::Call(std::uint32_t tag, std::uint32_t deadline_ms,
                           const std::string& hex) {
  call_time = world.now();
  const std::size_t before = Count(callee, "request ");
  if (Cmd(caller, "call",
          "1 32 " + std::to_string(deadline_ms) + " " + std::to_string(tag) + " " +
              hex) != 0) {
    return Expect(false, "the call was refused"), 0U;
  }
  if (!Until([&] { return Count(callee, "request ") > before; })) {
    return Expect(false, "no request at the callee"), 0U;
  }
  const std::vector<std::string> lines = Lines(callee, "request");
  const std::vector<std::string> w = Split(lines.back());
  if (!Expect(w.size() == 6U && w[5] == hex && w[2] == "1" && w[3] == "32",
              "the request is not the call: " + lines.back())) {
    return 0U;
  }
  std::uint64_t id = 0;
  return ParseU64(w[1], &id) ? static_cast<std::uint32_t>(id) : 0U;
}

}  // namespace tpp_interop
