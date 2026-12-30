// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/fake_core.h fake_core.h: a scriptable stand-in for
 * the C API of Link, so that the runner can be tested without the real core. The test
 * binary defines the tpp_link_* functions of tpp/link/functions.h itself; nothing here is
 * linked into linkvec_run. @ingroup link_tests */
#ifndef TPP_TESTS_VEC_FAKE_CORE_H_
#define TPP_TESTS_VEC_FAKE_CORE_H_

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "link/tests/vectors/parser/bytes.h"
#include "link/tests/vectors/harness/funcs.h"
#include "tpp/link.h"

namespace linkvec {
namespace fake {

/** What the fake core remembers and how it behaves; one global, restored by Reset. */
struct Core {
  /** The configuration given to tpp_link_init. */
  tpp_link_config cfg = {};
  /** The link pointer returned by init (the memory block). */
  tpp_link* link = nullptr;
  /** True when init was given 8-byte aligned memory of at least the size it asked for. */
  bool memory_ok = false;
  /** True between init and deinit. */
  bool live = false;
  /** The state returned by tpp_link_get_state. */
  std::uint32_t state = TPP_LINK_STATE_CLOSED;
  /** The value returned by tpp_link_next_deadline. */
  std::uint64_t deadline = TPP_LINK_NO_DEADLINE;
  /** The counters returned by tpp_link_get_counters. */
  tpp_link_counters counters = {};
  /** The units that tpp_link_poll_send hands out, oldest first; an empty queue means
   * out_len 0. */
  std::deque<Bytes> tx;
  /** Poll_send reports an out_len above the buffer. */
  bool tx_too_long = false;
  /** Poll_send writes one byte beyond the buffer. */
  bool tx_overrun = false;
  /** The id that tpp_link_call returns. */
  std::uint32_t next_call_id = 1;
  /** The last now_ms an entry point saw. */
  std::uint64_t last_now = 0;
  /** The nonce of the last transport_up. */
  std::uint32_t up_nonce = 0;
  /** Every entry point called, by name, with its argument bytes in hex when it has any
   * ("receive 0102"). */
  std::vector<std::string> log;
  /** The result to return for an entry point name ("publish", "close", ...); OK when
   * absent. */
  std::map<std::string, std::int32_t> result;
  /** Called after the log entry of each entry point (name, bytes) and before it returns:
   * a test emits callbacks here. */
  std::function<void(const std::string&, const Bytes&)> on_call;
};

/** The one fake core. */
Core& Instance();

/** Remembers the on_result of the last publish, call or ping, for EmitResult. */
void SetResultCallback(void (*cb)(void*, const tpp_link_result*), void* user);

/** Restores the defaults: no hook, no queued units, state CLOSED, counters zero. */
void Reset();

/** Calls on_event of the configuration the way the core would. */
void EmitEvent(std::uint32_t code, std::int32_t arg);

/** Calls on_message; returns what the handler returned. */
std::int32_t EmitMessage(std::uint32_t ch, std::uint32_t id, std::uint32_t ack,
                         const Bytes& payload);

/** Calls on_request; returns what the handler returned. */
std::int32_t EmitRequest(std::uint32_t ch, std::uint32_t id, std::uint32_t call,
                         std::uint32_t deadline, const Bytes& payload);

/** Calls the on_result of the last publish, call or ping the runner gave. */
void EmitResult(std::uint32_t call, std::uint32_t status, const Bytes& payload);

/** Asks the nonce source of the configuration. */
std::uint32_t AskNonce();

/** The frame functions as a correct, independent implementation (CRC-32 and canonical
 * COBS). */
const FrameApi& FakeFrame();

}  // namespace fake
}  // namespace linkvec

#endif  // TPP_TESTS_VEC_FAKE_CORE_H_
