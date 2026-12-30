// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/common/fuzz_util.cc Failure report and hex text of the fuzz targets
 * (fuzz_util.h). @ingroup link_fuzz */
#include "link/fuzz/common/fuzz_util.h"

#include <cstdio>
#include <cstdlib>

namespace tpp_fuzz {

/// Prints the failed invariant and aborts.
void Fail(const char* expr, const char* file, int line) {
  std::fprintf(stderr, "INVARIANT FAILED: %s (%s:%d)\n", expr, file, line);
  std::fflush(stderr);
  std::abort();
}

/// The bytes of hex text; any other character ends a half-read byte and is skipped.
Bytes FromHex(const char* text) {
  Bytes out;
  int high = -1;
  for (const char* p = text; *p != 0; ++p) {
    int v = -1;
    if (*p >= '0' && *p <= '9') {
      v = *p - '0';
    }
    if (*p >= 'a' && *p <= 'f') {
      v = *p - 'a' + 10;
    }
    if (*p >= 'A' && *p <= 'F') {
      v = *p - 'A' + 10;
    }
    if (v < 0) {
      high = -1;
    } else if (high < 0) {
      high = v;
    } else {
      out.push_back(static_cast<std::uint8_t>(high * 16 + v));
      high = -1;
    }
  }
  return out;
}

/// The size bytes at data as upper-case hex, with a space between bytes.
std::string ToHex(const std::uint8_t* data, std::size_t size) {
  static const char kDigits[] = "0123456789ABCDEF";
  std::string out;
  for (std::size_t i = 0; i < size; ++i) {
    if (i != 0) {
      out += ' ';
    }
    out += kDigits[data[i] >> 4];
    out += kDigits[data[i] & 15u];
  }
  return out;
}

}  // namespace tpp_fuzz
