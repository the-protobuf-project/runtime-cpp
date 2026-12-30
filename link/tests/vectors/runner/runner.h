// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/runner.h runner.h: runs one case of a vector file
 * against the C API of Link and reports the first failure. @ingroup link_tests */
#ifndef TPP_TESTS_VEC_RUNNER_H_
#define TPP_TESTS_VEC_RUNNER_H_

#include <cstdint>
#include <deque>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "link/tests/vectors/harness/funcs.h"
#include "link/tests/vectors/parser/model.h"
#include "link/tests/vectors/runner/record.h"
#include "link/tests/vectors/harness/sec_harness.h"
#include "tpp/link.h"

namespace linkvec {

/** Runs one case, link case or function case, of the file at path. True when it passed,
 * else *failure is filled. */
bool RunCase(const std::string& path, const Case& c, const FrameApi& frame,
             Failure* failure);

/** One link case: builds the link from the "link" keys, runs the steps in order, and
 * checks the callback record. */
class Runner {
 public:
  /** Prepares a run of c (a link case of the file at path); the case must outlive the
   * runner. Nothing enters the core yet. */
  Runner(const std::string& path, const Case& c);
  /** Gives the link back. */
  ~Runner();
  /** Not copyable: the link holds a pointer to the runner. */
  Runner(const Runner&) = delete;
  /** Not copyable. */
  Runner& operator=(const Runner&) = delete;

  /** Runs the case. True when every step passed and the record is empty at "end"; else
   * *failure says where and why. */
  bool Run(Failure* failure);

  /** The on_message handler: records the message, returns the result set by "on_message".
   */
  std::int32_t OnMessage(const tpp_link_message* m);
  /** The on_request handler: records the request, replies inside the handler when asked,
   * returns the set result. */
  std::int32_t OnRequest(const tpp_link_request* r);
  /** The on_result callback of publish, call and ping: records the result. */
  void OnResult(const tpp_link_result* r);
  /** The on_event handler: records the event unless the case ignores it. */
  void OnEvent(const tpp_link_event* e);
  /** The item handler: on_item at the callee (an ITEM, side = true) or on_ritem at the
   * caller (an RITEM); records it, returns the result set by "on_item". */
  std::int32_t OnItem(const tpp_link_item* it, bool at_callee);
  /** The nonce source: the next value of the queue; an empty queue fails the case and
   * returns 1. */
  std::uint32_t OnNonce();

 private:
  /** Builds the configuration, asks for the state size and calls tpp_link_init; false
   * (and a failure) when it cannot. */
  bool Setup();
  /** Fills cfg_ from the "link" keys of the case. */
  void BuildConfig();
  /** Runs one step: a checking step reads the core, any other step first needs an empty
   * record. */
  void Exec(const Step& s);
  /** Runs a step that does something. */
  void Do(const Step& s);
  /** The publish step. */
  void DoPublish(const Step& s);
  /** The call step. */
  void DoCall(const Step& s);
  /** The tx step: one poll_send into a buffer of exactly the wire unit size, with a guard
   * behind it. */
  void DoTx(const Step& s);
  /** The clock step: sets the time of the case without entering the core; the next entry
   * point runs the timers that are due. Not a doing step. */
  void DoClock(const Step& s);
  /** Sets the clock to ms for the step named verb; false (and a failure) when it would go
   * back. */
  bool SetClock(const char* verb, std::uint64_t ms);
  /** Every other step that does something: now, up, down, set_mtu, nonce, rx, cancel,
   * reply, ping, close, handlers. */
  void DoSimple(const Step& s);
  /** Protected sessions (runner_sec.cc): when the case is a required side, makes the
   * harness and enables security; false (and a failure) when it cannot. */
  bool SetupSecurity();
  /** The steps ephemeral and send_counter (runner_sec.cc). */
  void DoSecurity(const Step& s);
  /** The steps of streaming calls: item, end, ritem, consume, on_item (runner_strm.cc).
   */
  void DoStream(const Step& s);
  /** Runs a step that checks: got, state, count, deadline. */
  void Check(const Step& s);
  /** The got steps: pops the oldest record and compares the keys written. */
  void CheckGot(const Step& s);
  /** Compares a recorded event with a "got event" step; differences go to *diffs. */
  void CheckEvent(const Step& s, const Record& r, std::vector<std::string>* diffs);
  /** The count step. */
  void CheckCount(const Step& s);
  /** Fails when callbacks are left in the record; line and before say where and before
   * which step. */
  void CheckEmpty(int line, const std::string& before);
  /** True when actual is expected; else records a failure that names what (a C function)
   * and both results. */
  bool Expect(std::int32_t actual, std::int32_t expected, const char* what);
  /** Copies len bytes of a callback payload into *out; false (and a failure) for a NULL
   * pointer or an absurd length. */
  bool CopyPayload(const std::uint8_t* p, std::uint32_t len, const char* what,
                   Bytes* out);
  /** Records the first failure at the line of the current step (or of "end" when no step
   * runs). */
  void Fail(const std::string& message);
  /** Records the first failure at line. */
  void FailAt(int line, const std::string& message);

  /** The vector file, for messages. */
  std::string path_;
  /** The case that runs. */
  const Case& case_;
  /** The configuration given to init (mtu follows set_mtu). */
  tpp_link_config cfg_ = {};
  /** The codec ids of cfg_.codecs. */
  std::vector<std::uint8_t> codecs_;
  /** The memory block of the link: uint64_t elements, so aligned to 8. */
  std::vector<std::uint64_t> block_;
  /** The link, or null before init. */
  tpp_link* link_ = nullptr;
  /** The security part of a required side, or null for an off side. */
  std::unique_ptr<SecHarness> sec_;
  /** The callbacks not yet consumed by a "got" step, oldest first. */
  std::deque<Record> records_;
  /** The nonces queued by "nonce" steps. */
  std::deque<std::uint32_t> nonces_;
  /** Event codes of "ignore event". */
  std::set<std::uint32_t> ignored_;
  /** The clock in milliseconds. */
  std::uint64_t now_ = 0;
  /** The largest mtu so far; the poll_send buffer is sized for it. */
  std::uint32_t max_mtu_ = 0;
  /** What on_message returns. */
  std::int32_t message_result_ = TPP_LINK_OK;
  /** What the item handlers return. */
  std::int32_t item_result_ = TPP_LINK_OK;
  /** What on_request returns. */
  std::int32_t request_result_ = TPP_LINK_OK;
  /** True when on_request replies inside the handler. */
  bool reply_inside_ = false;
  /** Status of that reply. */
  std::int32_t reply_status_ = 0;
  /** Payload of that reply. */
  Bytes reply_payload_;
  /** The step that runs, or null at the start and at "end". */
  const Step* current_ = nullptr;
  /** True after the first failure. */
  bool failed_ = false;
  /** The first failure. */
  Failure failure_;
};

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_RUNNER_H_
