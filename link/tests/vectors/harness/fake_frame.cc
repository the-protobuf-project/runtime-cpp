// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/fake_frame.cc fake_frame.cc: CRC-32/ISO-HDLC and
 * canonical COBS written from spec.md 4.3 and 4.4, independent of the C core.
 * @ingroup link_tests */
#include <algorithm>

#include "link/tests/vectors/harness/fake_core.h"

namespace linkvec {
namespace fake {
namespace {

/// A plain CRC-32 written for the vectors, to check them against more than one
/// implementation.
std::int32_t Update(std::uint32_t crc, const std::uint8_t* data, std::uint32_t len,
                    std::uint32_t* out) {
  std::uint32_t c = ~crc;
  for (std::uint32_t i = 0; i < len; ++i) {
    c ^= data[i];
    for (int k = 0; k < 8; ++k) {
      c = (c >> 1) ^ ((c & 1u) != 0 ? 0xEDB88320u : 0u);
    }
  }
  *out = ~c;
  return TPP_LINK_OK;
}

/// The CRC-32 of a packet with its two prefix words, little-endian, written for the
/// vectors.
std::int32_t Packet(std::uint32_t first, std::uint32_t second, const std::uint8_t* packet,
                    std::uint32_t len, std::uint32_t* out) {
  std::uint8_t prefix[8];
  for (int i = 0; i < 4; ++i) {
    prefix[i] = static_cast<std::uint8_t>(first >> (8 * i));
    prefix[4 + i] = static_cast<std::uint8_t>(second >> (8 * i));
  }
  std::uint32_t crc = 0;
  (void)Update(0, prefix, 8, &crc);
  return Update(crc, packet, len, out);
}

/// A plain COBS encoder written for the vectors.
std::int32_t Encode(const std::uint8_t* in, std::uint32_t len, std::uint8_t* out,
                    std::uint32_t cap, std::uint32_t* out_len) {
  Bytes enc;
  std::uint32_t pos = 0;
  for (;;) {
    std::uint32_t n = 0;
    while (n < 254 && pos + n < len && in[pos + n] != 0) {
      ++n;
    }
    enc.push_back(static_cast<std::uint8_t>(n + 1));
    enc.insert(enc.end(), in + pos, in + pos + n);
    pos += n;
    if (pos == len) {
      break;
    }
    pos += n == 254
               ? 0u
               : 1u;  // a full block has no zero after it; a short one ends at a zero
  }
  *out_len = static_cast<std::uint32_t>(enc.size());
  if (enc.size() > cap) {
    return TPP_LINK_E_BUFFER_TOO_SMALL;
  }
  std::copy(enc.begin(), enc.end(), out);
  return TPP_LINK_OK;
}

/// A plain COBS decoder written for the vectors; InvalidArgument for a frame that is not
/// COBS.
std::int32_t Decode(const std::uint8_t* in, std::uint32_t len, std::uint8_t* out,
                    std::uint32_t cap, std::uint32_t* out_len) {
  Bytes dec;
  std::uint32_t pos = 0;
  while (pos < len) {
    const std::uint32_t code = in[pos++];
    if (code == 0 || pos + code - 1 > len) {
      return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (std::find(in + pos, in + pos + code - 1, std::uint8_t{0}) !=
        in + pos + code - 1) {
      return TPP_LINK_E_INVALID_ARGUMENT;  // a 00 data byte inside a block is an error
                                           // too
    }
    dec.insert(dec.end(), in + pos, in + pos + code - 1);
    pos += code - 1;
    if (code != 255 && pos < len) {
      dec.push_back(0);
    }
  }
  *out_len = static_cast<std::uint32_t>(dec.size());
  if (dec.size() > cap) {
    return TPP_LINK_E_BUFFER_TOO_SMALL;
  }
  std::copy(dec.begin(), dec.end(), out);
  return TPP_LINK_OK;
}

}  // namespace

/// The frame functions as a correct, independent implementation (CRC-32 and canonical
/// COBS).
const FrameApi& FakeFrame() {
  static const FrameApi api = {&Update, &Packet, &Encode, &Decode};
  return api;
}

}  // namespace fake
}  // namespace linkvec
