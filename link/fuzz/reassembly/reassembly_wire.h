// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/fuzz/reassembly/reassembly_wire.h
 * The wire side of the reassembly fuzz target, written from spec.md and independent of the core: CRC-32 and COBS (sections 4.3 and
 * 4.4), varints, the data pattern, the builders of the packets that the scripted peer sends, and a reader of the packets that the
 * link sends. Test code: it uses the standard library and is never part of the core.
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_REASSEMBLY_WIRE_H_
#define TPP_FUZZ_REASSEMBLY_WIRE_H_

#include <cstddef>
#include <cstdint>

#include "link/fuzz/common/fuzz_util.h"

namespace tpp_fuzz {

/** CRC-32/ISO-HDLC of bytes (section 4.3), continuing the CRC of an earlier part (0 to start). */
std::uint32_t Crc32(const Bytes& bytes, std::uint32_t crc = 0);

/** The canonical COBS encoding of content, without the delimiter (section 4.4). */
Bytes CobsEncode(const Bytes& content);

/** Decodes a frame; false for a 00 byte (as a code or as a data byte) or a block that runs past the end. */
bool CobsDecode(const Bytes& frame, Bytes* content);

/** Appends v as a varint, low group first. Mode 0 is minimal; 1 not minimal; 2 longer than 3 bytes; 3 cut off (continuation bit set). */
void PutVarint(Bytes* out, std::uint32_t v, int mode = 0);

/** The length of v as a minimal varint. */
std::uint32_t VarintLen(std::uint32_t v);

/** The payload byte at position pos of the message (channel, acknowledged, seq): every fragment of a message carries this pattern. */
std::uint8_t Pattern(unsigned channel, unsigned ack, unsigned seq, unsigned pos);

/** The fields of a DATA packet of the scripted peer; the payload bytes are the pattern from offset (or from 0 when not FRAG). */
struct DataSpec {
  unsigned channel = 1, kind = 0, seq = 0, ack = 0, frag = 0; /**< channel and kind nibbles, seq, ACKREQ and FRAG flags */
  std::uint32_t offset = 0, total = 0;                        /**< FRAG: offset and, at offset 0, total_len */
  std::uint32_t id = 32, call_id = 1, deadline = 5000;        /**< message header fields */
  unsigned status = 0, n = 0;                                 /**< REPLY status; payload bytes */
  unsigned control_extra = 0;                                 /**< bits OR-ed into the control byte (reserved flags, format) */
  int varint_mode = 0;                                        /**< PutVarint mode of offset and total_len */
  bool header = true;                                         /**< false leaves the message header out */
  Bytes body;                                                 /**< when not empty, the payload as it is instead of the pattern */
};

/** With the environment variable TPP_FUZZ_TRACE set, prints what (a direction or an event) and the bytes on stderr; else nothing. */
void Trace(const char* what, const std::uint8_t* data, std::size_t size);

/** The DATA packet of spec. */
Bytes BuildData(const DataSpec& spec);

/** An ACK packet: final with status, or with progress the offset varint (status then is 0 in a correct one). */
Bytes BuildAck(unsigned channel, unsigned status, unsigned seq, bool progress, std::uint32_t offset, int varint_mode = 0);

/** A HELLO of the scripted peer: versions 1, max_packet 244, 3 names. */
Bytes BuildHello(bool echoed, std::uint32_t nonce, std::uint32_t echo, std::uint32_t max_message, unsigned frag_window, bool reliable);

/** A packet the link sent, as far as the target reads it. */
struct Out {
  int type = -1;                                                                        /**< 0 HELLO, 1 DATA, 2 ACK; -1 when malformed */
  unsigned channel = 0, kind = 0, seq = 0, status = 0, ack = 0, frag = 0, progress = 0; /**< DATA and ACK fields */
  std::uint32_t offset = 0, nonce = 0;                                                  /**< a fragment's or a progress ACK's offset; a HELLO's my_nonce */
};

/** Reads a packet that the link sent; false when the core broke a rule of section 3 (a reserved bit, a short packet, a bad varint). */
bool ParseOut(const Bytes& packet, Out* out);

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_REASSEMBLY_WIRE_H_
