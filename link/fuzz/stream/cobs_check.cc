// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/stream/cobs_check.cc CheckFrame and CheckContent: the COBS decoder,
 * the canonical encoder and the CRC against reference versions. @ingroup link_fuzz */
#include <algorithm>
#include <cstring>

#include "link/fuzz/packet/packet_check.h"
#include "link/fuzz/stream/stream_check.h"
#include "tpp/link/frame/cobs.h"
#include "tpp/link/frame/crc32.h"

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

/** The encoder of spec.md section 4.4, written from the text. */
Bytes RefEncode(const Bytes& d) {
  Bytes out;
  std::size_t i = 0;
  for (;;) {
    std::size_t run = 0;
    while (run < 254 && i + run < d.size() && d[i + run] != 0) {
      ++run;
    }
    out.push_back(static_cast<std::uint8_t>(run + 1));
    out.insert(out.end(), d.begin() + static_cast<std::ptrdiff_t>(i),
               d.begin() + static_cast<std::ptrdiff_t>(i + run));
    i += run;
    if (run == 254) {
      if (i == d.size()) {
        break;
      }
    } else if (i < d.size()) {
      ++i;  // the zero that ended the run; go on even when it was the last byte
    } else {
      break;
    }
  }
  return out;
}

/** The decoder of section 4.4, written from the text; false for an error. */
bool RefDecode(const Bytes& f, Bytes* out) {
  out->clear();
  std::size_t i = 0;
  while (i < f.size()) {
    const std::size_t c = f[i++];
    if (c == 0 || c - 1 > f.size() - i) {
      return false;
    }
    if (std::find(f.begin() + static_cast<std::ptrdiff_t>(i),
                  f.begin() + static_cast<std::ptrdiff_t>(i + c - 1),
                  0) != f.begin() + static_cast<std::ptrdiff_t>(i + c - 1)) {
      return false;  // a 00 data byte
    }
    out->insert(out->end(), f.begin() + static_cast<std::ptrdiff_t>(i),
                f.begin() + static_cast<std::ptrdiff_t>(i + c - 1));
    i += c - 1;
    if (c < 255 && i < f.size()) {
      out->push_back(0);
    }
  }
  return true;
}

/** A frame is canonical unless its last block is 01 right after a block of 254 bytes
 * (code FF): the encoder adds no such block. */
bool IsCanonical(const Bytes& f) {
  std::size_t prev = 0;
  std::size_t last = 0;
  for (std::size_t i = 0; i < f.size(); i += f[i]) {
    prev = last;
    last = f[i];
  }
  return !(last == 1 && prev == 255);
}

/** The core decoder on a frame: out of place with cap = len and exactly len bytes, in
 * place, and the capacity edges. */
bool CoreDecode(const Bytes& frame, Bytes* content) {
  const u32 len = static_cast<u32>(frame.size());
  Bytes out(len);
  u32 n = 0xDEADu;
  const std::int32_t rc = tpp_link_cobs_decode(frame.data(), len, out.data(), len, &n);
  Bytes inplace = frame;
  u32 n2 = 0xBEEFu;
  TPP_FUZZ_CHECK(tpp_link_cobs_decode(inplace.data(), len, inplace.data(), len, &n2) ==
                 rc);
  Bytes ref;
  TPP_FUZZ_CHECK(
      (rc == TPP_LINK_OK) ==
      RefDecode(frame, &ref));  // INVALID_ARGUMENT exactly when the reference fails
  if (rc != TPP_LINK_OK) {
    TPP_FUZZ_CHECK(rc == TPP_LINK_E_INVALID_ARGUMENT);
    return false;
  }
  TPP_FUZZ_CHECK(n <= len && n == n2 &&
                 n == ref.size());  // the output is never longer than the frame
  out.resize(n);
  TPP_FUZZ_CHECK(out == ref && std::equal(out.begin(), out.end(), inplace.begin()));
  Bytes exact(n);
  u32 n3 = 0;
  TPP_FUZZ_CHECK(tpp_link_cobs_decode(frame.data(), len, exact.data(), n, &n3) ==
                     TPP_LINK_OK &&
                 n3 == n && exact == out);
  if (n > 0) {
    Bytes small(n - 1);
    TPP_FUZZ_CHECK(tpp_link_cobs_decode(frame.data(), len, small.data(), n - 1, &n3) ==
                   TPP_LINK_E_BUFFER_TOO_SMALL);
  }
  *content = out;
  return true;
}

/** crc32_update in pieces equals one call, and crc32_packet equals the update over the
 * 8-byte prefix and the packet. */
void CheckCrc(const Bytes& c) {
  const u32 len = static_cast<u32>(c.size());
  const std::uint8_t* d = c.empty() ? nullptr : c.data();
  const u32 cut = len / 3;
  u32 whole = 0, a = 0, b = 0, packet = 0, chained = 0;
  TPP_FUZZ_CHECK(tpp_link_crc32_update(0, d, len, &whole) == TPP_LINK_OK);
  TPP_FUZZ_CHECK(tpp_link_crc32_update(0, d, cut, &a) == TPP_LINK_OK);
  TPP_FUZZ_CHECK(tpp_link_crc32_update(a, d + cut, len - cut, &b) == TPP_LINK_OK &&
                 b == whole);
  const u32 first = len * 2654435761u;
  const std::uint8_t prefix[8] = {static_cast<std::uint8_t>(first),
                                  static_cast<std::uint8_t>(first >> 8),
                                  static_cast<std::uint8_t>(first >> 16),
                                  static_cast<std::uint8_t>(first >> 24),
                                  4,
                                  3,
                                  2,
                                  1};
  TPP_FUZZ_CHECK(tpp_link_crc32_update(0, prefix, 8, &a) == TPP_LINK_OK);
  TPP_FUZZ_CHECK(tpp_link_crc32_update(a, d, len, &chained) == TPP_LINK_OK);
  TPP_FUZZ_CHECK(tpp_link_crc32_packet(first, 0x01020304u, d, len, &packet) ==
                     TPP_LINK_OK &&
                 packet == chained);
}

}  // namespace

/// Checks the core encoder against the reference on content, with buffers that fit, are
/// exact and are short.
void CheckContent(const Bytes& content) {
  const u32 len = static_cast<u32>(content.size());
  const std::uint8_t* d = content.empty() ? nullptr : content.data();
  const Bytes ref = RefEncode(content);
  Bytes big(ref.size() + 8);
  u32 n = 0xDEADu;
  TPP_FUZZ_CHECK(tpp_link_cobs_encode(d, len, big.data(), static_cast<u32>(big.size()),
                                      &n) == TPP_LINK_OK);
  TPP_FUZZ_CHECK(n == ref.size() && std::equal(ref.begin(), ref.end(), big.begin()));
  TPP_FUZZ_CHECK(
      n <= std::max<u32>(1u, tpp_link_cobs_fmax(
                                 len)));  // Fmax of section 4.4; 1 byte for no content
  TPP_FUZZ_CHECK(std::find(ref.begin(), ref.end(), 0) == ref.end() && IsCanonical(ref));
  Bytes exact(n);
  u32 m = 0;
  TPP_FUZZ_CHECK(tpp_link_cobs_encode(d, len, exact.data(), n, &m) == TPP_LINK_OK &&
                 m == n && exact == ref);
  Bytes small(n - 1);
  TPP_FUZZ_CHECK(tpp_link_cobs_encode(d, len, small.data(), n - 1, &m) ==
                 TPP_LINK_E_BUFFER_TOO_SMALL);
  Bytes back;
  TPP_FUZZ_CHECK(CoreDecode(ref, &back) && back == content);
  CheckCrc(content);
}

/// Checks a frame: its decoding, and the encoding of that again.
void CheckFrame(const Bytes& frame) {
  TPP_FUZZ_CHECK(!frame.empty() &&
                 std::find(frame.begin(), frame.end(), 0) == frame.end());
  Bytes content;
  if (!CoreDecode(frame, &content)) {
    return;
  }
  TPP_FUZZ_CHECK(content.size() <= frame.size());
  CheckContent(content);
  const bool same =
      RefEncode(content) == frame;  // the core encoder agrees with it (CheckContent)
  TPP_FUZZ_CHECK(
      same ==
      IsCanonical(frame));  // encode(decode(x)) == x exactly for the canonical frames
  CheckParse(content);      // the decoded unit goes on to the packet parser
}

}  // namespace tpp_fuzz
