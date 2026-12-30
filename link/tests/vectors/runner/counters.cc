// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/counters.cc counters.cc: the 35 counters of spec.md
 * section 3.6 and section 13, and the four of a build with security, by their names in
 * vectors.md. @ingroup link_tests */
#include <iterator>

#include "link/tests/vectors/parser/names.h"

namespace linkvec {
namespace {

#define LV_COUNTER(n, f) {n, &tpp_link_counters::f}
const CounterRef kCounters[] = {
    LV_COUNTER("PACKETS_IN", packets_in),
    LV_COUNTER("PACKETS_OUT", packets_out),
    LV_COUNTER("RETRANSMITS", retransmits),
    LV_COUNTER("SESSIONS_OPENED", sessions_opened),
    LV_COUNTER("SESSIONS_LOST", sessions_lost),
    LV_COUNTER("WOULD_BLOCK", would_block),
    LV_COUNTER("CALLS_EXPIRED", calls_expired),
    LV_COUNTER("HANDLER_BAD_RESULT", handler_bad_result),
    LV_COUNTER("BAD_FORMAT", drop_bad_format),
    LV_COUNTER("BAD_TYPE", drop_bad_type),
    LV_COUNTER("RESERVED_FLAG", drop_reserved_flag),
    LV_COUNTER("TRUNCATED", drop_truncated),
    LV_COUNTER("BAD_VARINT", drop_bad_varint),
    LV_COUNTER("BAD_FRAGMENT", drop_bad_fragment),
    LV_COUNTER("BAD_HELLO", drop_bad_hello),
    LV_COUNTER("CRC", drop_crc),
    LV_COUNTER("COBS", drop_cobs),
    LV_COUNTER("FRAME_TOO_LONG", drop_frame_too_long),
    LV_COUNTER("EMPTY_FRAME", drop_empty_frame),
    LV_COUNTER("OVERSIZE", drop_oversize),
    LV_COUNTER("NOT_ESTABLISHED", drop_not_established),
    LV_COUNTER("STALE_SEQ", drop_stale_seq),
    LV_COUNTER("GAP", drop_gap),
    LV_COUNTER("NO_SLOT", drop_no_slot),
    LV_COUNTER("NO_CHANNEL", drop_no_channel),
    LV_COUNTER("UNSOLICITED_ACK", drop_unsolicited_ack),
    LV_COUNTER("BAD_ACK", drop_bad_ack),
    LV_COUNTER("PROTOCOL", drop_protocol),
    LV_COUNTER("REFUSED_NOT_OPEN", refused_not_open),
    LV_COUNTER("REFUSED_UNKNOWN_ID", refused_unknown_id),
    LV_COUNTER("REFUSED_UNSUPPORTED", refused_unsupported),
    LV_COUNTER("REFUSED_NO_HANDLER", refused_no_handler),
    LV_COUNTER("REFUSED_MALFORMED", refused_malformed),
    LV_COUNTER("REFUSED_TOO_LARGE", refused_too_large),
    LV_COUNTER("REFUSED_BUSY", refused_busy),
};
#undef LV_COUNTER

// The four counters that a build with security adds (spec.md section 3.6): they are read
// with tpp_link_get_security_counters.
const CounterRef kSecurityCounters[] = {
    {"PLAIN", nullptr, &tpp_link_security_counters::plain},
    {"NO_KEYS", nullptr, &tpp_link_security_counters::no_keys},
    {"REPLAY", nullptr, &tpp_link_security_counters::replay},
    {"AUTH", nullptr, &tpp_link_security_counters::auth},
};

}  // namespace

/// Finds a counter by name, among those of the core and those of a build with security;
/// null if there is none.
const CounterRef* FindCounter(const std::string& name) {
  for (const CounterRef& c : kCounters) {
    if (name == c.name) {
      return &c;
    }
  }
  for (const CounterRef& c : kSecurityCounters) {
    if (name == c.name) {
      return &c;
    }
  }
  return nullptr;
}

/// The table of the counters of the core, and its length in *count.
const CounterRef* AllCounters(std::size_t* count) {
  *count = std::size(kCounters);
  return kCounters;
}

}  // namespace linkvec
