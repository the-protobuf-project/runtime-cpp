// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/stream/stream_check.cc CheckStream: arbitrary chunks into
 * tpp_link_cobs_stream_push, against a model of the splitter of spec.md section 4.4.
 * @ingroup link_fuzz */
#include "link/fuzz/stream/stream_check.h"

#include <algorithm>
#include <cstring>

#include "tpp/link/frame/cobs.h"

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

/** The stream as it goes on the wire: each piece (length byte, content) as COBS(content)
 * and a delimiter. */
Bytes BuildStream(const Bytes& rest) {
  Bytes stream;
  for (std::size_t pos = 0; pos < rest.size();) {
    const u32 code = rest[pos++];
    // Lengths 192..255 mean 447..510 bytes, so that the 254-byte block boundaries come
    // up.
    const std::size_t want = code + ((code & 0xC0u) == 0xC0u ? 255u : 0u);
    const std::size_t take = std::min(want, rest.size() - pos);
    const Bytes content(rest.begin() + static_cast<std::ptrdiff_t>(pos),
                        rest.begin() + static_cast<std::ptrdiff_t>(pos + take));
    pos += take;
    Bytes frame(tpp_link_cobs_fmax(static_cast<u32>(take)) + 1);
    u32 n = 0;
    TPP_FUZZ_CHECK(tpp_link_cobs_encode(content.data(), static_cast<u32>(take),
                                        frame.data(), static_cast<u32>(frame.size()),
                                        &n) == TPP_LINK_OK);
    if (code % 5 == 0) {
      stream.push_back(0);  // an idle-gap 00 in front (section 4.4)
    }
    stream.insert(stream.end(), frame.begin(), frame.begin() + n);
    stream.push_back(0);
  }
  return stream;
}

/** What the splitter must do, byte by byte: the bytes since the last 00, up to Fmax; one
 * more sets overflow. */
struct Model {
  explicit Model(u32 max) : fmax(max) {}
  u32 Push(std::uint8_t byte) {
    if (handed_out) {  // the caller has read the last frame
      seg.clear();
      handed_out = false;
    }
    if (byte != 0) {
      if (seg.size() < fmax) {
        seg.push_back(byte);
      } else {
        overflow = true;
      }
      return TPP_LINK_STREAM_MORE;
    }
    if (overflow) {
      seg.clear();
      overflow = false;
      return TPP_LINK_STREAM_TOO_LONG;
    }
    if (seg.empty()) {
      return TPP_LINK_STREAM_EMPTY;
    }
    handed_out = true;
    return TPP_LINK_STREAM_FRAME;
  }
  u32 fmax;
  Bytes seg;
  bool overflow = false, handed_out = false;
};

/** The decoder and its buffer are the only state: moving both to other places between
 * chunks changes nothing. */
void Relocate(tpp_link_decoder* d, Bytes* buf) {
  Bytes moved(*buf);
  std::fill(buf->begin(), buf->end(), static_cast<std::uint8_t>(0xEE));
  *buf = std::move(moved);
  const tpp_link_decoder copy = *d;
  std::memset(d, 0xEE, sizeof *d);
  *d = copy;
}

/// Checks that the stream decoder refuses null arguments with InvalidArgument.
void CheckMisuse() {
  tpp_link_decoder d = {};
  std::uint8_t b[4] = {};
  u32 r = 0;
  TPP_FUZZ_CHECK(tpp_link_cobs_stream_push(nullptr, b, 4, 1, &r) ==
                 TPP_LINK_E_INVALID_ARGUMENT);
  TPP_FUZZ_CHECK(tpp_link_cobs_stream_push(&d, b, 4, 1, nullptr) ==
                 TPP_LINK_E_INVALID_ARGUMENT);
  TPP_FUZZ_CHECK(tpp_link_cobs_stream_push(&d, nullptr, 4, 1, &r) ==
                 TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace

/// The largest frame for selector: one of a table, or selector + 1.
u32 FmaxFor(std::uint8_t selector) {
  static const u32 kTable[16] = {1,   2,   5,   20,  24,   248,  249,   254,
                                 255, 256, 508, 509, 1000, 4096, 65535, 65798};
  return selector >= 0x80 ? kTable[selector & 15u] : selector + 1u;
}

/// Checks one input: the stream decoder over its bytes, with the Fmax and the options of
/// its first two bytes.
void CheckStream(const std::uint8_t* data, std::size_t size) {
  CheckMisuse();
  const u32 fmax = FmaxFor(size > 0 ? data[0] : 0);
  const u32 csel = size > 1 ? data[1] : 0;
  const Bytes rest(data + std::min<std::size_t>(size, 2), data + size);
  const Bytes stream = (csel & kStructured) != 0 ? BuildStream(rest) : rest;
  const u32 cap =
      std::min<u32>(fmax, 65535u);  // frame_len is 16 bits: a larger Fmax acts as 65535
  Bytes buf(cap);                   // exactly the capacity the core may use
  tpp_link_decoder d;
  std::memset(&d, 0, sizeof d);
  Model model(cap);
  u32 rng = csel * 2654435761u + 1u;
  std::size_t left = 0;  // bytes left in the current chunk
  for (const std::uint8_t byte : stream) {
    if (left == 0) {  // a new chunk of 1..19 bytes (an empty chunk would change nothing:
                      // the push takes one byte)
      rng ^= rng << 13;
      rng ^= rng >> 17;
      rng ^= rng << 5;
      left = rng % 19u + 1u;
      if (cap <= 1024u || (rng & 0x70u) == 0) {
        Relocate(&d, &buf);  // big buffers: now and then, a copy costs
      }
    }
    --left;
    u32 result = 99;
    TPP_FUZZ_CHECK(tpp_link_cobs_stream_push(&d, buf.data(), fmax, byte, &result) ==
                   TPP_LINK_OK);
    const u32 expect = model.Push(byte);
    TPP_FUZZ_CHECK(result == expect);
    TPP_FUZZ_CHECK(d.frame_len <= cap);  // never more than Fmax buffered
    const bool open = expect == TPP_LINK_STREAM_MORE || expect == TPP_LINK_STREAM_FRAME;
    TPP_FUZZ_CHECK(d.frame_len == (open ? model.seg.size() : 0u));
    TPP_FUZZ_CHECK(d.frame_len == 0 ||
                   std::memcmp(buf.data(), model.seg.data(), d.frame_len) == 0);
    if (expect == TPP_LINK_STREAM_FRAME) {
      CheckFrame(Bytes(buf.begin(), buf.begin() + d.frame_len));
    }
  }
  if (stream.size() <= 4096) {
    CheckContent(stream);  // any bytes are content too: the round trip
  }
}

}  // namespace tpp_fuzz
