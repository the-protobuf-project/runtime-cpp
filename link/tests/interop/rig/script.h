// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/rig/script.h A scripted conversation of two peers on a
 * lossless link: what each scenario of docs/interop.md section 8.5 is written with.
 * @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_SCRIPT_H_
#define TPP_HOST_INTEROP_SCRIPT_H_

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "link/tests/interop/rig/world.h"

namespace tpp_interop {

/// The two bytes of the item n of a scenario as a HEX word (n, then 3 n modulo 256).
std::string ItemHex(std::uint32_t n);

/// One scenario run: a world, the caller side (0 = A or 1 = B), the first failure, and
/// helpers that send commands and wait for lines.
class Script {
 public:
  /// A script over the peers of o with the stream windows of the caller and the callee;
  /// the caller is side 0 or 1.
  Script(RunOptions o, std::uint32_t window_caller, std::uint32_t window_callee,
         int caller);
  /// Stops the peers.
  ~Script() {
    world.Stop();
  }
  /// Starts the peers and runs until both sessions are open; false (with the failure
  /// recorded) when that did not happen.
  bool Open();
  /// Starts the peers (init and up) and does nothing else; false (with the failure
  /// recorded) when that failed.
  bool Start();
  /// Sends "NAME T REST" to side and returns the rc line; a failed peer is a failure and
  /// gives INT32_MIN.
  std::int32_t Cmd(int side, const std::string& name, const std::string& rest = "");
  /// Like Cmd, again after every instant the world moves on, while the answer is
  /// WOULD_BLOCK (-1), for at most 60 s of virtual time.
  std::int32_t Retry(int side, const std::string& name, const std::string& rest);
  /// Starts a call on channel 1, id 32 with the tag, deadline and request bytes (HEX);
  /// waits for the request at the callee and returns its call id, or 0 (recorded).
  std::uint32_t Call(std::uint32_t tag, std::uint32_t deadline_ms,
                     const std::string& hex);
  /// Settles the world and moves the clock until pred holds, for at most ms of virtual
  /// time; false when it did not.
  bool Until(const std::function<bool()>& pred, std::uint64_t ms = 60000);
  /// Lets ms of virtual time pass, settling at every instant that has something due.
  void Quiet(std::uint64_t ms);
  /// The event lines of side whose first word is word, each as one string.
  std::vector<std::string> Lines(int side, const std::string& word) const;
  /// How many event lines of side start with prefix (a whole line or its first words).
  std::size_t Count(int side, const std::string& prefix) const;
  /// The time at which the first event line of side starting with prefix was read, or 0
  /// when there is none.
  std::uint64_t When(int side, const std::string& prefix) const;
  /// The number V (1..10) of the counters line of side.
  std::uint64_t Counter(int side, unsigned v);
  /// Records what as the failure when cond is false (the first one stays).
  bool Expect(bool cond, const std::string& what);
  /// The first failure, empty when none.
  const std::string& fail() const {
    return fail_;
  }
  /// The side that calls, and the side that serves.
  int caller, callee;
  /// The world.
  World world;
  /// The virtual time at which Call issued its call.
  std::uint64_t call_time = 0;

 private:
  /// The world's failure becomes ours.
  void Absorb();
  /// The failure.
  std::string fail_;
};

/// One scenario: its name, the stream windows of the caller and of the callee, the
/// profile ("none": nothing lost or delayed; "latency": every unit delayed 50 ms) and its
/// steps.
struct Scenario {
  /// The name on the command line.
  const char* name;
  /// The stream windows of the caller and the callee.
  std::uint32_t window_caller, window_callee;
  /// True when every unit is delayed by 50 ms (the link of the cancel and deadline
  /// scenarios).
  bool latency;
  /// The steps; failures are recorded in the script.
  void (*run)(Script& s);
  /// True for a scenario of protected peers that must not open (scenarios_sec.cc): the
  /// peers are only started, and "all" does not run it.
  bool closed = false;
};

/// The tag that every scenario gives its call.
inline constexpr std::uint32_t kTag = 7;

/// The lines "WORD WHO HEX(n)" for n = 1..count, in order (WHO is a call id for item
/// lines and the tag for ritem lines).
std::vector<std::string> ExpectedLines(const std::string& word, const std::string& who,
                                       std::uint32_t count);

/// Sends the item n of the request stream, waits until the callee has it and takes it
/// (consume).
void PushItem(Script& s, std::uint32_t call, std::uint32_t n);

/// Sends the item n of the reply stream, waits until the caller has it and takes it
/// (consume).
void PullItem(Script& s, std::uint32_t call, std::uint32_t n);

/// The callee replies with status 0 and the bytes hex; checks that the caller's only
/// result line is "result TAG want".
void FinishCall(Script& s, std::uint32_t call, const std::string& hex,
                const std::string& want);

/// Adds the scenarios of the four shapes (scenarios_shapes.cc), of flow control
/// (scenarios_flow.cc) and of ending a call (scenarios_end.cc).
void AddShapeScenarios(std::vector<Scenario>* out);
/// See AddShapeScenarios.
void AddFlowScenarios(std::vector<Scenario>* out);
/// See AddShapeScenarios.
void AddEndScenarios(std::vector<Scenario>* out);
/// See AddShapeScenarios; the scenarios of protected peers that must not open
/// (scenarios_sec.cc), which "all" leaves out.
void AddSecurityScenarios(std::vector<Scenario>* out);

/// The scenarios of the shapes (scenarios_shapes.cc), of flow control (scenarios_flow.cc)
/// and of ending a call (scenarios_end.cc).
const std::vector<Scenario>& AllScenarios();

/// Runs the scenario called o.scenario ("all": every one), each with A calling and then
/// with B calling, prints a line for each run, and returns the number of failed runs.
int RunScenarios(const RunOptions& o);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_SCRIPT_H_
