/**
 * @file packet_check.h
 * The checks of the packet fuzz target (packet.h of the core): tpp_link_pkt_parse, tpp_link_pkt_head, the varints and the
 * fragment room, on arbitrary bytes. Every check aborts through TPP_FUZZ_CHECK on a violated invariant.
 */
#ifndef TPP_FUZZ_PACKET_CHECK_H_
#define TPP_FUZZ_PACKET_CHECK_H_

#include <cstddef>
#include <cstdint>

#include "link/fuzz/fuzz_util.h"

namespace tpp_fuzz {

/**
 * Parses in as a packet. A packet that parses has its fields and its body inside the input, and rebuilt with the builders
 * (HELLO, DATA, ACK) it gives the same bytes, where the format is canonical; a parse that fails names a known drop reason.
 */
void CheckParse(const Bytes& in);

/**
 * Parses in (after its first byte, which is the kind) as a message header of every kind: the fields are in range, the header
 * is inside the input, and rebuilt in a DATA packet it gives the same bytes. Also the varint reader and writer, and the room.
 */
void CheckHead(const Bytes& in);

/**
 * Reads the bytes as the fields of a HELLO, an ACK or a DATA packet (with or without a message header) and builds it: a builder
 * stays inside the capacity (BUFFER_TOO_SMALL says the size needed), and what it builds the parser reads back as the same fields.
 */
void CheckBuild(const Bytes& in);

/** The packet fuzz target: CheckParse, CheckHead and CheckBuild on the bytes. */
void CheckPacket(const std::uint8_t* data, std::size_t size);

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_PACKET_CHECK_H_
