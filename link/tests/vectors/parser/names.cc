// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/names.cc names.cc: the tables behind names.h, checked
 * against vectors.md section 2: the RESULT names, the events (CAN_SEND, NAMES_DIFFER,
 * SCHEMAS_DIFFER, INCOMPATIBLE_VERSION and NO_COMMON_CODEC have no argument), the
 * SESSION_LOST causes, the 35 counters (counters.cc). @ingroup link_tests */
#include "link/tests/vectors/parser/names.h"

#include <iterator>

#include "link/tests/vectors/parser/bytes.h"
#include "tpp/link/security.h"

namespace linkvec {
namespace {

/// A name of a vector and its value.
struct NameValue {
  const char* name;
  std::int32_t value;
};

const NameValue kResults[] = {
    {"OK", TPP_LINK_OK},
    {"WOULD_BLOCK", TPP_LINK_E_WOULD_BLOCK},
    {"NOT_OPEN", TPP_LINK_E_NOT_OPEN},
    {"TOO_LARGE", TPP_LINK_E_TOO_LARGE},
    {"UNKNOWN_ID", TPP_LINK_E_UNKNOWN_ID},
    {"NO_CODEC", TPP_LINK_E_NO_CODEC},
    {"INVALID_ARGUMENT", TPP_LINK_E_INVALID_ARGUMENT},
    {"NOT_FOUND", TPP_LINK_E_NOT_FOUND},
    {"BUSY", TPP_LINK_E_BUSY},
    {"NO_HANDLER", TPP_LINK_E_NO_HANDLER},
    {"UNSUPPORTED", TPP_LINK_E_UNSUPPORTED},
    // Not RESULTs of a step, but results the C functions can give; used in failure
    // messages.
    {"BUFFER_TOO_SMALL", TPP_LINK_E_BUFFER_TOO_SMALL},
    {"ABI_MISMATCH", TPP_LINK_E_ABI_MISMATCH},
    {"BAD_STATE", TPP_LINK_E_BAD_STATE},
};
constexpr std::size_t kStepResults =
    11;  // the first entries of kResults are the RESULT names a step may write

const NameValue kEvents[] = {
    {"OPEN", TPP_LINK_EV_OPEN},
    {"SESSION_LOST", TPP_LINK_EV_LOST},
    {"CAN_SEND", TPP_LINK_EV_CAN_SEND},
    {"NAMES_DIFFER", TPP_LINK_EV_NAMES_DIFFER},
    {"SCHEMAS_DIFFER", TPP_LINK_EV_SCHEMAS_DIFFER},
    {"INCOMPATIBLE_VERSION", TPP_LINK_EV_INCOMPATIBLE},
    {"NO_COMMON_CODEC", TPP_LINK_EV_NO_CODEC},
    {"ESTABLISHED_NOT_OPEN", TPP_LINK_EV_NOT_OPEN},
    {"CALL_CANCELLED", TPP_LINK_EV_CALL_CANCELLED},
    {"CALL_EXPIRED", TPP_LINK_EV_CALL_EXPIRED},
    {"REQUEST_END", TPP_LINK_EV_REQUEST_END},
    {"STREAM_FAILED", TPP_LINK_EV_STREAM_FAILED},
    {"SECURITY_REFUSED", TPP_LINK_EV_SECURITY_REFUSED},
    {"SECURITY_DIFFERS", TPP_LINK_EV_SECURITY_DIFFERS},
};

// Causes of SESSION_LOST (spec 8.7). LOCAL_CLOSE has no code: Link raises no event for
// it.
const NameValue kCauses[] = {
    {"RETRIES", TPP_LINK_LOST_RETRIES},
    {"CLOSE_RECEIVED", TPP_LINK_LOST_CLOSE},
    {"PEER_RESTART", TPP_LINK_LOST_PEER_RESTART},
    {"TRANSPORT_DOWN", TPP_LINK_LOST_TRANSPORT_DOWN},
    {"SETUP_TIMEOUT", TPP_LINK_LOST_SETUP_TIMEOUT},
    {"MTU", TPP_LINK_LOST_MTU},
    {"SECURITY", TPP_LINK_LOST_SECURITY},
};

// Final ACK statuses of spec 5.3 that can refuse a SETUP (the argument of
// ESTABLISHED_NOT_OPEN is one of 2, 4, 7).
const NameValue kAckStatuses[] = {
    {"BUSY", 1},     {"TOO_LARGE", 2},  {"UNKNOWN_ID", 3}, {"UNSUPPORTED", 4},
    {"NOT_OPEN", 5}, {"NO_HANDLER", 6}, {"MALFORMED", 7},  {"AUTH", TPP_LINK_STATUS_AUTH},
};

const NameValue kStates[] = {
    {"CLOSED", TPP_LINK_STATE_CLOSED},
    {"HELLO", TPP_LINK_STATE_HELLO},
    {"ESTABLISHED", TPP_LINK_STATE_ESTABLISHED},
    {"OPEN", TPP_LINK_STATE_OPEN},
};

/// Looks up name in the first limit rows of table; false when it is not there.
template <std::size_t N>
bool Find(const NameValue (&table)[N], const std::string& name, std::int32_t* value,
          std::size_t limit = N) {
  for (std::size_t i = 0; i < N && i < limit; ++i) {
    if (name == table[i].name) {
      *value = table[i].value;
      return true;
    }
  }
  return false;
}

/// The name of value in table, or null.
template <std::size_t N>
const char* NameOf(const NameValue (&table)[N], std::int32_t value) {
  for (std::size_t i = 0; i < N; ++i) {
    if (table[i].value == value) {
      return table[i].name;
    }
  }
  return nullptr;
}

}  // namespace

/// Maps a RESULT name to its TPP_LINK_OK or TPP_LINK_E_* value; false if unknown.
bool LookupResult(const std::string& name, std::int32_t* value) {
  return Find(kResults, name, value, kStepResults);
}

/// Maps the RESULT name a handler returns to its value, MALFORMED included
/// (INVALID_ARGUMENT); false if unknown.
bool LookupHandlerResult(const std::string& name, std::int32_t* value) {
  if (name == "MALFORMED") {
    *value = TPP_LINK_E_INVALID_ARGUMENT;  // api.md 6.1: a handler answers MALFORMED by
                                           // returning INVALID_ARGUMENT
    return true;
  }
  return LookupResult(name, value);
}

/// The RESULT name of a value, or the number in decimal when it has none.
std::string ResultName(std::int32_t value) {
  const char* n = NameOf(kResults, value);
  return n != nullptr ? n : std::to_string(value);
}

/// Maps an event name to its TPP_LINK_EV_* code; false if unknown.
bool LookupEvent(const std::string& name, std::uint32_t* code) {
  std::int32_t v = 0;
  if (!Find(kEvents, name, &v)) {
    return false;
  }
  *code = static_cast<std::uint32_t>(v);
  return true;
}

/// The event name of a code, or "EV_" and the number when it has none.
std::string EventName(std::uint32_t code) {
  const char* n = NameOf(kEvents, static_cast<std::int32_t>(code));
  return n != nullptr ? n : "EV_" + std::to_string(code);
}

/// True when the event may carry "arg=" in a vector.
bool EventTakesArg(const std::string& event) {
  return event == "OPEN" || event == "ESTABLISHED_NOT_OPEN" ||
         event == "SECURITY_REFUSED" || event == "SESSION_LOST" ||
         event == "CALL_CANCELLED" || event == "CALL_EXPIRED" || event == "REQUEST_END" ||
         event == "STREAM_FAILED";
}

/// Maps the argument written after "arg=" for an event to the value of
/// tpp_link_event.arg; false if the event takes none or the name is unknown.
bool LookupEventArg(const std::string& event, const std::string& text,
                    std::int32_t* value) {
  if (event == "ESTABLISHED_NOT_OPEN" || event == "SECURITY_REFUSED") {
    return Find(kAckStatuses, text, value);
  }
  if (event == "SESSION_LOST") {
    return Find(kCauses, text, value);
  }
  std::uint32_t n = 0;
  if ((event == "OPEN" || event == "CALL_CANCELLED" || event == "CALL_EXPIRED" ||
       event == "REQUEST_END" || event == "STREAM_FAILED") &&
      ParseDec32(text, &n) && n <= INT32_MAX) {
    *value = static_cast<std::int32_t>(n);
    return true;
  }
  return false;
}

/// The argument of an event of the given code as vectors.md writes it (a cause or status
/// name, else a number).
std::string EventArgText(std::uint32_t code, std::int32_t arg) {
  const char* n = nullptr;
  if (code == TPP_LINK_EV_NOT_OPEN || code == TPP_LINK_EV_SECURITY_REFUSED) {
    n = NameOf(kAckStatuses, arg);
  } else if (code == TPP_LINK_EV_LOST) {
    n = NameOf(kCauses, arg);
  }
  return n != nullptr ? n : std::to_string(arg);
}

/// Maps a session state name to TPP_LINK_STATE_*; false if unknown.
bool LookupState(const std::string& name, std::uint32_t* value) {
  std::int32_t v = 0;
  if (!Find(kStates, name, &v)) {
    return false;
  }
  *value = static_cast<std::uint32_t>(v);
  return true;
}

/// The state name of a value, or the number in decimal when it has none.
std::string StateName(std::uint32_t value) {
  const char* n = NameOf(kStates, static_cast<std::int32_t>(value));
  return n != nullptr ? n : std::to_string(value);
}

}  // namespace linkvec
