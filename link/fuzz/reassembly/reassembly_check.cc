// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_check.cc CheckReassembly: a link brought to OPEN
 * by a scripted peer, then driven by the input (see reassembly_check.h).
 * @ingroup link_fuzz */
#include "link/fuzz/reassembly/reassembly_check.h"

#include <cstdio>

#include "link/fuzz/reassembly/reassembly_script.h"

namespace tpp_fuzz {
namespace {

constexpr int kMaxSteps = 160;

/** The counters of tpp_link_counters after its two header words, in the order of the
 * struct. */
constexpr const char* kCounterNames[36] = {"packets_in",
                                           "packets_out",
                                           "retransmits",
                                           "sessions_opened",
                                           "sessions_lost",
                                           "would_block",
                                           "calls_expired",
                                           "handler_bad_result",
                                           "bad_format",
                                           "bad_type",
                                           "reserved_flag",
                                           "truncated",
                                           "bad_varint",
                                           "bad_fragment",
                                           "bad_hello",
                                           "crc",
                                           "cobs",
                                           "frame_too_long",
                                           "empty_frame",
                                           "oversize",
                                           "not_established",
                                           "stale_seq",
                                           "gap",
                                           "no_slot",
                                           "no_channel",
                                           "unsolicited_ack",
                                           "bad_ack",
                                           "protocol",
                                           "refused_not_open",
                                           "refused_unknown_id",
                                           "refused_unsupported",
                                           "refused_no_handler",
                                           "refused_malformed",
                                           "refused_too_large",
                                           "refused_busy",
                                           "reserved"};

/** Prints what the runs exercised when the process ends, so that a stub (no delivery, no
 * publish) shows. */
struct Report {
  unsigned long long runs = 0, counters[36] = {};
  ~Report() {
    if (runs == 0) {
      return;
    }
    const auto total = [](int which) {
      return static_cast<unsigned long long>(Model::Total(which));
    };
    std::fprintf(stderr,
                 "reassembly: runs=%llu deliveries=%llu acknowledged=%llu "
                 "checked_against_model=%llu fragmented_deliveries=%llu "
                 "publish_ok=%llu publish_unsupported=%llu publish_refused=%llu "
                 "sessions_opened=%llu sessions_lost=%llu final_acks=%llu\n",
                 runs, total(0), total(1), total(2), total(9), total(3), total(4),
                 total(8), total(5), total(6), total(7));
    std::fprintf(stderr, "counters:");
    for (int i = 0; i < 35; ++i) {
      std::fprintf(stderr, " %s=%llu", kCounterNames[i], counters[i]);
    }
    std::fprintf(stderr, "\n");
  }
};

}  // namespace

/// Checks one input: the link it describes, opened by the scripted peer, through every
/// step of the script.
void CheckReassembly(const std::uint8_t* data, std::size_t size) {
  static Report report;
  ++report.runs;
  Reader reader(data, size);
  Harness h(DecodeParams(reader));
  TPP_FUZZ_CHECK(h.ok());
  Script script(&h);
  TPP_FUZZ_CHECK(script.Handshake() &&
                 h.State() ==
                     TPP_LINK_STATE_OPEN);  // the scripted peer opens the session
  h.Check(0);
  for (int step = 0; step < kMaxSteps && !reader.Done(); ++step) {
    h.Check(script.Step(reader));
  }
  for (int i = 0; i < 36; ++i) {
    report.counters[i] += h.Counters()[i + 2];
  }
  h.Finish();
}

}  // namespace tpp_fuzz
