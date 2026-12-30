// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_seeds.cc The seed corpus of the reassembly
 * target (see reassembly_seeds.h and the input format of reassembly_script.h).
 * @ingroup link_fuzz */
#include "link/fuzz/reassembly/reassembly_seeds.h"

namespace tpp_fuzz {
namespace {

using Seed = std::pair<std::string, Bytes>;

/** Builds one input: the parameter bytes, then steps. Sizes are indexes of the tables of
 * the script (40 bytes = 8, 100 = 9, 256 = 12). */
class Builder {
 public:
  /** binding 0..3, mtu index 0..2, own frag_window index, peer_window index 0..3. */
  Builder(unsigned binding, unsigned mtu, unsigned window, unsigned peer_window)
      : in_{b(binding | (mtu << 2) | (window << 4)), b(peer_window << 5), 0} {}
  /** A DATA step. act: 0 next, 1 new message, 2 new, 3 copy, 4 gap, 5 first again. size
   * and unit are table indexes; kind code as in Script::Data. */
  Builder& Data(unsigned ch, unsigned ack, unsigned act, unsigned size, unsigned unit,
                unsigned kind = 0, unsigned id = 0) {
    in_.insert(in_.end(), {0, b(ch | (ack << 6)), b(act), 0,
                           b(size | (unit << 4) | (id << 6)), b(kind)});
    return *this;
  }
  /** A whole message of n fragments of the same kind: the first (new) and n - 1 more. */
  Builder& Message(unsigned ch, unsigned ack, unsigned fragments, unsigned size,
                   unsigned unit, unsigned kind = 0) {
    Data(ch, ack, 1, size, unit, kind);
    for (unsigned i = 1; i < fragments; ++i) {
      Data(ch, ack, 0, size, unit, kind);
    }
    return *this;
  }
  /** The clock moves by kClock[sel]. */
  Builder& Clock(unsigned sel) {
    in_.insert(in_.end(), {7, b(sel)});
    return *this;
  }
  /** A step with fields as they are. */
  Builder& Raw(std::initializer_list<unsigned> bytes) {
    for (const unsigned v : bytes) {
      in_.push_back(b(v));
    }
    return *this;
  }
  /** The input. */
  const Bytes& Result() const {
    return in_;
  }

 private:
  static std::uint8_t b(unsigned v) {
    return static_cast<std::uint8_t>(v);
  }
  Bytes in_;
};

}  // namespace

/// The seed inputs of the reassembly target, each with its name.
std::vector<std::pair<std::string, Bytes>> ReassemblySeeds() {
  std::vector<Seed> s;
  const auto add = [&s](const char* name, const Builder& b) {
    s.emplace_back(name, b.Result());
  };
  add("x4_publish40_acked",
      Builder(0, 0, 1, 1)
          .Message(3, 1, 3, 8, 0));  // spec.md X4: 40 bytes in 20-byte packets
  add("publish40_progress_acks", Builder(1, 0, 2, 1).Message(3, 1, 3, 8, 0));
  add("publish40_window1", Builder(1, 0, 0, 0).Message(1, 1, 3, 8, 0));
  add("best_effort100", Builder(0, 0, 1, 1).Message(1, 0, 7, 9, 0));
  add("whole_acked_and_best_effort", Builder(0, 2, 1, 1)
                                         .Message(1, 1, 1, 3, 3)
                                         .Message(1, 0, 1, 3, 3)
                                         .Message(2, 1, 1, 0, 3));
  add("crc_256_in_64", Builder(2, 1, 1, 1).Message(2, 1, 5, 12, 2));
  add("stream_255_in_244",
      Builder(3, 2, 1, 1).Message(1, 1, 2, 11, 3).Message(1, 0, 2, 11, 3));
  add("two_channels_interleaved", Builder(0, 0, 1, 1)
                                      .Data(1, 1, 1, 8, 0)
                                      .Data(2, 1, 1, 8, 0)
                                      .Data(1, 1, 0, 8, 0)
                                      .Data(2, 1, 0, 8, 0)
                                      .Data(1, 1, 0, 8, 0)
                                      .Data(2, 1, 0, 8, 0));
  add("third_transfer_is_busy", Builder(0, 0, 1, 1)
                                    .Data(1, 1, 1, 8, 0)
                                    .Data(2, 1, 1, 8, 0)
                                    .Data(3, 1, 1, 8, 0)
                                    .Data(1, 1, 0, 8, 0)
                                    .Data(3, 1, 0, 8, 0));
  add("duplicate_gap_restart", Builder(1, 0, 1, 1)
                                   .Data(1, 1, 1, 9, 0)
                                   .Data(1, 1, 3, 9, 0)
                                   .Data(1, 1, 4, 9, 0)
                                   .Data(1, 1, 5, 9, 0)
                                   .Data(1, 1, 0, 9, 0));
  add("reassembly_timeout",
      Builder(0, 0, 1, 1).Data(1, 1, 1, 8, 0).Clock(13).Data(1, 1, 0, 8, 0).Clock(13));
  add("request_fragmented",
      Builder(0, 0, 1, 1).Message(2, 1, 4, 9, 0, 9).Data(2, 1, 1, 0, 3, 13));
  add("too_large_and_empty", Builder(0, 0, 1, 1)
                                 .Message(1, 1, 1, 15, 3)
                                 .Message(1, 1, 1, 13, 3)
                                 .Message(1, 1, 1, 0, 3));
  add("peer_restart_in_a_message", Builder(0, 0, 1, 1)
                                       .Data(1, 1, 1, 8, 0)
                                       .Raw({0x0C, 1})
                                       .Raw({0x87, 0})
                                       .Message(1, 1, 3, 8, 0));
  add("publish_and_ack", Builder(0, 0, 1, 1)
                             .Raw({0x0A, 0x09, 0x08, 0x00})
                             .Raw({0x04, 0x01, 0x00, 0x00})
                             .Clock(9)
                             .Clock(9));
  add("publish_fragmented_progress_acks", Builder(1, 0, 1, 1)
                                              .Raw({10, 9, 9, 0})
                                              .Raw({4, 1, 2, 14})
                                              .Raw({4, 1, 2, 30})
                                              .Raw({4, 1, 2, 60})
                                              .Raw({4, 1, 0, 0}));
  add("publish_retransmitted", Builder(1, 0, 1, 1)
                                   .Raw({10, 9, 9, 0})
                                   .Clock(7)
                                   .Clock(9)
                                   .Clock(10)
                                   .Clock(11)
                                   .Clock(12)
                                   .Clock(14));
  add("publish_best_effort_fragmented",
      Builder(0, 0, 1, 1).Raw({10, 1, 9, 0}).Raw({9}).Raw({9}));
  add("ping_on_channel_zero", Builder(0, 0, 1, 1).Data(0, 1, 1, 2, 3, 0));
  return s;
}

}  // namespace tpp_fuzz
