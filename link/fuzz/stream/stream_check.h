// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/stream/stream_check.h
 * The checks of the stream fuzz target (cobs.h and crc32.h of the core): arbitrary chunks
 * into the COBS stream splitter, then the decoder and the canonical encoder on every
 * frame that comes out.
 *
 * Input format of CheckStream: byte 0 selects Fmax (FmaxFor), byte 1 seeds the chunk
 * sizes and, with kStructured set, says that the rest is a list of (length byte, content)
 * pieces that the target COBS-encodes and delimits itself, so that the splitter sees
 * valid frames; otherwise the rest is the stream as it is.
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_STREAM_CHECK_H_
#define TPP_FUZZ_STREAM_CHECK_H_

#include <cstddef>
#include <cstdint>

#include "link/fuzz/common/fuzz_util.h"

namespace tpp_fuzz {

/** Bit 7 of byte 1 of a stream input: the rest is content pieces, not wire bytes. */
inline constexpr std::uint8_t kStructured = 0x80;

/** The Fmax that byte 0 selects: 1..128 for 0..127; a table of the interesting ones (249,
 * 255, 65535, 65798, ...) for 128..255. */
std::uint32_t FmaxFor(std::uint8_t selector);

/**
 * One frame the splitter handed out (no delimiter, no zero byte): it decodes like the
 * reference decoder, in place too; the decoded length is at most the frame length; the
 * canonical encoder gives the frame back exactly when the frame is canonical.
 */
void CheckFrame(const Bytes& frame);

/** Content bytes: the encoder gives the reference encoding of at most Fmax size, with no
 * zero, and the decoder gives the content back; the CRC is the same however it is split.
 */
void CheckContent(const Bytes& content);

/** The stream fuzz target: see the input format above. */
void CheckStream(const std::uint8_t* data, std::size_t size);

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_STREAM_CHECK_H_
