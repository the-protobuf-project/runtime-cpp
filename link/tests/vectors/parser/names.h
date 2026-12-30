// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/names.h names.h: the names of the linkvec format
 * (RESULT, event, cause, ack status, state, counter) and the C constants they stand for.
 * @ingroup link_tests */
#ifndef TPP_TESTS_VEC_NAMES_H_
#define TPP_TESTS_VEC_NAMES_H_

#include <cstddef>
#include <cstdint>
#include <string>

#include "tpp/link.h"
#include "tpp/link/security.h"

namespace linkvec {

/** A counter name of vectors.md and the member of tpp_link_counters that holds it. */
struct CounterRef {
  /** The name written in a "count" step, for example CRC or REFUSED_BUSY. */
  const char* name;
  /** The member of tpp_link_counters with this counter. */
  std::uint32_t tpp_link_counters::* field;
  /** For the four counters of a build with security (PLAIN, NO_KEYS, REPLAY, AUTH): the
   * member of tpp_link_security_counters; then field is null. */
  std::uint32_t tpp_link_security_counters::* sec_field = nullptr;
};

/** Maps a RESULT name (OK, WOULD_BLOCK, ... UNSUPPORTED) to its TPP_LINK_OK or
 * TPP_LINK_E_* value; false if unknown. */
bool LookupResult(const std::string& name, std::int32_t* value);

/**
 * Like LookupResult for the RESULT of on_message and on_request, which also takes
 * MALFORMED (vectors.md section 2). MALFORMED is the handler return value
 * TPP_LINK_E_INVALID_ARGUMENT (api.md 6.1, Handler results): the answer of the core is
 * the ACK MALFORMED.
 */
bool LookupHandlerResult(const std::string& name, std::int32_t* value);

/** The RESULT name of a value, or the number in decimal when it has none. */
std::string ResultName(std::int32_t value);

/** Maps an event name (OPEN, SESSION_LOST, INCOMPATIBLE_VERSION, ...) to its
 * TPP_LINK_EV_* code; false if unknown. */
bool LookupEvent(const std::string& name, std::uint32_t* code);

/** The event name of a code, or "EV_" and the number when it has none. */
std::string EventName(std::uint32_t code);

/** Maps the argument written after "arg=" for an event to the value of
 * tpp_link_event.arg; false if the event takes none. */
bool LookupEventArg(const std::string& event, const std::string& text,
                    std::int32_t* value);

/** True when the event may carry "arg=" in a vector (OPEN, ESTABLISHED_NOT_OPEN,
 * SESSION_LOST, CALL_CANCELLED, CALL_EXPIRED). */
bool EventTakesArg(const std::string& event);

/** The argument of an event of the given code as vectors.md writes it (a cause or status
 * name, else a number). */
std::string EventArgText(std::uint32_t code, std::int32_t arg);

/** Maps a session state name (CLOSED, HELLO, ESTABLISHED, OPEN) to TPP_LINK_STATE_*;
 * false if unknown. */
bool LookupState(const std::string& name, std::uint32_t* value);

/** The state name of a value, or the number in decimal when it has none. */
std::string StateName(std::uint32_t value);

/** Finds a counter by name, one of the 35 or one of the four of a build with security;
 * null if there is none. */
const CounterRef* FindCounter(const std::string& name);

/** The table of all 35 counters of spec.md section 3.6, and its length in *count. */
const CounterRef* AllCounters(std::size_t* count);

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_NAMES_H_
