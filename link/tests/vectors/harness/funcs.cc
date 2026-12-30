// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/funcs.cc funcs.cc: the function cases (no link): crc,
 * cobs_encode and cobs_decode against the frame functions. @ingroup link_tests */
#include <algorithm>
#include <string>
#include <vector>

#include "link/tests/vectors/parser/bytes.h"
#include "link/tests/vectors/parser/names.h"
#include "link/tests/vectors/harness/funcs.h"

namespace linkvec {
namespace {

constexpr std::size_t kGuard = 16;
constexpr std::uint8_t kFill = 0xA5;
const std::uint8_t kNoBytes[1] = {0};

/// The data of b, or a valid pointer when it is empty.
const std::uint8_t* Ptr(const Bytes& b) {
  return b.empty() ? kNoBytes : b.data();
}

/// Reads 32 bits of b at at, little-endian.
std::uint32_t Le32(const Bytes& b, std::size_t at) {
  return static_cast<std::uint32_t>(b[at]) | static_cast<std::uint32_t>(b[at + 1]) << 8 |
         static_cast<std::uint32_t>(b[at + 2]) << 16 |
         static_cast<std::uint32_t>(b[at + 3]) << 24;
}

/// A result code as its name and number, such as "OK(0)".
std::string Rc(std::int32_t rc) {
  return ResultName(rc) + "(" + std::to_string(rc) + ")";
}

// One CRC computation against the expected value; *error says which function and how it
// differed.
bool CheckCrc(const char* what, std::int32_t rc, std::uint32_t got, std::uint32_t want,
              std::string* error) {
  if (rc != TPP_LINK_OK) {
    *error = std::string(what) + ": expected OK, actual " + Rc(rc);
  } else if (got != want) {
    *error = std::string(what) + ": expected " + Hex32(want) + ", actual " + Hex32(got);
  }
  return error->empty();
}

/// Runs a crc step: the CRC-32 of the packet with its prefix must be the value the vector
/// gives.
bool RunCrc(const FrameApi& api, const Step& s, std::string* error) {
  const Bytes prefix = s.Data("prefix");
  const Bytes packet = s.Data("packet");
  std::uint32_t want = 0;
  (void)ParseHex32(s.result, &want);
  const auto len = static_cast<std::uint32_t>(packet.size());
  std::uint32_t out = 0;
  if (prefix.size() == 8) {
    const std::int32_t rc =
        api.crc32_packet(Le32(prefix, 0), Le32(prefix, 4), Ptr(packet), len, &out);
    if (!CheckCrc("tpp_link_crc32_packet", rc, out, want, error)) {
      return false;
    }
  }
  std::uint32_t crc = 0;
  std::int32_t rc = TPP_LINK_OK;
  if (!prefix.empty()) {
    rc =
        api.crc32_update(0, Ptr(prefix), static_cast<std::uint32_t>(prefix.size()), &crc);
  }
  if (rc == TPP_LINK_OK) {
    rc = api.crc32_update(crc, Ptr(packet), len, &out);
  }
  if (!CheckCrc("tpp_link_crc32_update (prefix, then packet)", rc, out, want, error)) {
    return false;
  }
  crc = 0;  // the same again, one byte per call after the prefix: the CRC must continue
            // from its own result
  for (const Bytes* part : {&prefix, &packet}) {
    for (const std::uint8_t b : *part) {
      rc = api.crc32_update(crc, &b, 1, &crc);
      if (rc != TPP_LINK_OK) {
        break;
      }
    }
  }
  return CheckCrc("tpp_link_crc32_update (one byte at a time)", rc, crc, want, error);
}

// True when the guard bytes after a buffer of cap bytes are untouched.
bool GuardIntact(const std::vector<std::uint8_t>& buf, std::size_t cap) {
  for (std::size_t i = cap; i < buf.size(); ++i) {
    if (buf[i] != kFill) {
      return false;
    }
  }
  return true;
}

/// Runs an encode step: COBS of the input must be the bytes the vector gives, or the
/// error it gives.
bool RunEncode(const FrameApi& api, const Step& s, std::string* error) {
  Bytes in;
  Bytes want;
  (void)ParseBytes(s.pos, &in);
  (void)ParseBytes(s.result, &want);
  const std::size_t cap = in.size() + in.size() / 254 + 8;
  std::vector<std::uint8_t> buf(cap + kGuard, kFill);
  std::uint32_t n = UINT32_MAX;
  const std::int32_t rc =
      api.cobs_encode(Ptr(in), static_cast<std::uint32_t>(in.size()), buf.data(),
                      static_cast<std::uint32_t>(cap), &n);
  if (rc != TPP_LINK_OK || n > cap || !GuardIntact(buf, cap)) {
    *error = rc != TPP_LINK_OK
                 ? "tpp_link_cobs_encode: expected OK, actual " + Rc(rc)
                 : "tpp_link_cobs_encode: out_len " + std::to_string(n) +
                       " or a write beyond the buffer of " + std::to_string(cap);
    return false;
  }
  const Bytes got(buf.begin(), buf.begin() + static_cast<std::ptrdiff_t>(n));
  if (got != want) {
    *error = "tpp_link_cobs_encode: " + BytesMismatch(want, got);
    return false;
  }
  if (want.empty()) {
    return true;
  }
  // A buffer one byte short must be refused and left unwritten beyond its size.
  std::vector<std::uint8_t> small(want.size() + kGuard, kFill);
  const std::uint32_t short_cap = static_cast<std::uint32_t>(want.size()) - 1u;
  const std::int32_t rc2 = api.cobs_encode(Ptr(in), static_cast<std::uint32_t>(in.size()),
                                           small.data(), short_cap, &n);
  if (rc2 != TPP_LINK_E_BUFFER_TOO_SMALL || !GuardIntact(small, short_cap)) {
    *error =
        "tpp_link_cobs_encode with a buffer one byte short: expected "
        "BUFFER_TOO_SMALL(-3) and no write beyond it, actual " +
        Rc(rc2);
    return false;
  }
  return true;
}

/// Runs a decode step: the frames decoded from the input must be the ones the vector
/// gives, or the error it gives.
bool RunDecode(const FrameApi& api, const Step& s, std::string* error) {
  Bytes in;
  Bytes want;
  (void)ParseBytes(s.pos, &in);
  const bool expect_error = s.result == "ERROR";
  if (!expect_error) {
    (void)ParseBytes(s.result, &want);
  }
  const std::size_t cap = in.size() + 1;
  for (int in_place = 0; in_place < 2; ++in_place) {
    std::vector<std::uint8_t> buf(cap + kGuard, kFill);
    std::copy(in.begin(), in.end(), buf.begin());
    std::uint32_t n = UINT32_MAX;
    const std::uint8_t* src = in_place != 0 ? buf.data() : Ptr(in);
    const std::int32_t rc =
        api.cobs_decode(src, static_cast<std::uint32_t>(in.size()), buf.data(),
                        static_cast<std::uint32_t>(cap), &n);
    const std::string what =
        in_place != 0 ? "tpp_link_cobs_decode (in place)" : "tpp_link_cobs_decode";
    if (!GuardIntact(buf, cap)) {
      *error = what + " wrote beyond the buffer of " + std::to_string(cap) + " bytes";
      return false;
    }
    if (expect_error ? rc != TPP_LINK_E_INVALID_ARGUMENT : rc != TPP_LINK_OK) {
      *error = what + ": expected " +
               (expect_error ? "ERROR (INVALID_ARGUMENT(-2))" : "OK") + ", actual " +
               Rc(rc);
      return false;
    }
    if (!expect_error) {
      const Bytes got(buf.begin(),
                      buf.begin() + static_cast<std::ptrdiff_t>(n > cap ? 0 : n));
      if (n > cap || got != want) {
        *error = what + ": " +
                 (n > cap ? "out_len " + std::to_string(n) + " above the buffer"
                          : BytesMismatch(want, got));
        return false;
      }
    }
  }
  return true;
}

}  // namespace

/// Runs the single step of a function case against api; true when it passed, else *error
/// says what differed.
bool RunFunction(const FrameApi& api, const Step& step, std::string* error) {
  error->clear();
  switch (step.op) {
    case Op::kCrc:
      return RunCrc(api, step, error);
    case Op::kCobsEncode:
      return RunEncode(api, step, error);
    case Op::kCobsDecode:
      return RunDecode(api, step, error);
    default:
      *error = "not a function step";
      return false;
  }
}

}  // namespace linkvec
