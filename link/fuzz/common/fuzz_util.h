// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/common/fuzz_util.h
 * Shared helpers of the fuzz targets and the standalone driver: a byte vector, hex text,
 * and the failure report. Test code: it uses the standard library and is never part of
 * the core.
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_FUZZ_UTIL_H_
#define TPP_FUZZ_FUZZ_UTIL_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace tpp_fuzz {

/** A byte string. A vector holds exactly the bytes it was built with, so a sanitizer sees
 * a read or write past its end. */
using Bytes = std::vector<std::uint8_t>;

/** Reports a failed invariant on stderr and aborts: libFuzzer then saves the input, and
 * the driver prints it in hex. */
[[noreturn]] void Fail(const char* expr, const char* file, int line);

/** Checks an invariant of the code under test; a false condition is a finding. */
// clang-format off
#define TPP_FUZZ_CHECK(cond) do { if (!(cond)) ::tpp_fuzz::Fail(#cond, __FILE__, __LINE__); } while (false)
// clang-format on

/** Bytes from hex text: "10 10 07" and "101007" are the same; any other character
 * separates bytes. */
Bytes FromHex(const char* text);

/** The bytes as upper-case hex pairs separated by a space. */
std::string ToHex(const std::uint8_t* data, std::size_t size);

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_FUZZ_UTIL_H_
