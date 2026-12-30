// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/fuzz/reassembly/reassembly_script.h
 * The scripted peer and the steps of the reassembly fuzz target, and the input format.
 *
 * Input: three parameter bytes, then steps until the input ends (at most 160). Past the end every read gives 0.
 *   byte 0: bits 0-1 binding (0 BLE-like and reliable, 1 BLE-like not reliable, 2 CRC trailer, 3 stream); bits 2-3 mtu (20, 64, 244, 20);
 *           bits 4-5 own frag_window (1, 4, 8, 2); bit 6 reassembly timeout 500 ms; bit 7 the peer's RELIABLE bit off.
 *   byte 1: bits 0-3 handler results; bit 4 state block starts as 0xCD; bits 5-6 peer frag_window (1, 4, 8, 255).
 *   byte 2: bits 0-1 peer max_message (256, 100, 40, 1); bits 2-3 clock at the start (1000, 0xFFFFF000, 0x1FFFFFF00, 0).
 * Step: an op byte (bits 0-3 the op, bit 7: first bring the link to OPEN again if it is not), then the fields of the op.
 *   0-3, 14, 15 DATA: sel, act, twist, size, extra (channel, ACKREQ, kind, which fragment, what to break; see Script::Data)
 *   4 ACK: sel, mode, val.   5 raw packet: n, n bytes, chunk.   6 raw wire bytes: n, n bytes, chunk.   7, 8 clock: sel (kClock table).
 *   9 poll_send once.   10, 11 publish: sel, size, id.   12 HELLO of the peer: mode.   13 nothing.
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_REASSEMBLY_SCRIPT_H_
#define TPP_FUZZ_REASSEMBLY_SCRIPT_H_

#include <cstddef>
#include <cstdint>

#include "link/fuzz/reassembly/reassembly_link.h"

namespace tpp_fuzz {

/** Reads the input; past the end it reads 0. */
class Reader {
 public:
  /** Reads from data. */
  Reader(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
  /** The next byte, or 0. */
  unsigned U8() {
    return pos_ < size_ ? data_[pos_++] : 0u;
  }
  /** Up to n bytes. */
  Bytes Take(std::size_t n) {
    const std::size_t take = n < size_ - pos_ ? n : size_ - pos_;
    Bytes out(data_ + pos_, data_ + pos_ + take);
    pos_ += take;
    return out;
  }
  /** True when every byte is read. */
  bool Done() const {
    return pos_ >= size_;
  }

 private:
  const std::uint8_t* data_;   /**< the input */
  std::size_t size_, pos_ = 0; /**< its size, the read position */
};

/** The parameters from the first three bytes. */
Params DecodeParams(Reader& r);

/** The peer: its seqs and the message it is sending on each channel and space, and the steps that act as it. */
class Script {
 public:
  /** Acts on h. */
  explicit Script(Harness* h) : h_(h) {}
  /** The handshake against the link (transport up when CLOSED); true when the link is OPEN. */
  bool Handshake();
  /** Reads and runs one step; returns the clock advance of that step. */
  std::uint64_t Step(Reader& r);

 private:
  /** The message the peer is sending on one channel and ACKREQ space. */
  struct Plan {
    bool active = false, has_last = false;                   /**< fragments are left; last holds the last packet */
    unsigned seq = 0, kind = 0, unit = 20;                   /**< seq, kind nibble, packet size */
    std::uint32_t total = 0, id = 32, call_id = 1, next = 0; /**< payload length, header fields, next offset */
    DataSpec last;                                           /**< the last fragment sent, before any break */
  };
  /** A DATA step: the channel, ACKREQ and kind; which fragment (the next, a new message, a copy, a gap, the first again, raw fields); what to break. */
  void Data(Reader& r);
  /** An ACK step: final, progress or stray, for the link's last acknowledged message of a channel. */
  void Ack(Reader& r);
  /** Raw bytes: a packet to wrap for the binding, or wire bytes as they are. */
  void Raw(Reader& r, bool wrapped);
  /** A HELLO of the peer: 0 handshake or repeat, 1 restart with a new nonce, 3 invalid, else a repeat. */
  void Hello(unsigned mode);
  /** Gives the link a packet of the handshake. */
  void Feed(const Bytes& packet);
  /** The peer's SETUP: NAMES (3, as the link's), SCHEMA (as the link's), CODECS (protobuf). */
  Bytes Setup() const;
  Harness* h_;                    /**< the link under test */
  Plan plan_[16][2];              /**< by channel and ACKREQ */
  unsigned next_seq_[16][2] = {}; /**< the next seq of each space */
};

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_REASSEMBLY_SCRIPT_H_
