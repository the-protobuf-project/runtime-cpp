// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/stream/stream_items.h The items of the streaming run: each
 * one names its call and its number, and its length and bytes follow from both, so that a
 * repeat, a gap, a swap or a wrong byte is seen where the item arrives (docs/interop.md
 * section 8.5). @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_STREAM_ITEMS_H_
#define TPP_HOST_INTEROP_STREAM_ITEMS_H_

#include <cstdint>
#include <string>
#include <vector>

#include "link/tests/interop/peer/lp.h"

namespace tpp_interop {

/// The serial and the number of an item: the first 8 bytes of its payload, little endian.
struct ItemId {
  /// The serial of the call (from 1).
  std::uint32_t serial = 0;
  /// The number of the item within its call and direction (from 1).
  std::uint32_t n = 0;
};

/// The payload of item n of the call with this serial: serial and n in 8 bytes, then n %
/// 37 bytes that depend on both.
inline std::vector<std::uint8_t> ItemBytes(std::uint32_t serial, std::uint32_t n) {
  std::vector<std::uint8_t> b(8U + n % 37U);
  for (unsigned i = 0; i < 4; ++i) {
    b[i] = static_cast<std::uint8_t>(serial >> (8U * i)),
    b[4U + i] = static_cast<std::uint8_t>(n >> (8U * i));
  }
  for (std::size_t i = 8; i < b.size(); ++i) {
    b[i] = static_cast<std::uint8_t>(serial * 31U + n * 7U + i);
  }
  return b;
}

/// The same payload as a HEX word.
inline std::string ItemText(std::uint32_t serial, std::uint32_t n) {
  const std::vector<std::uint8_t> b = ItemBytes(serial, n);
  return ToHex(b.data(), b.size());
}

/// Reads the serial and the number out of a payload; false when it is shorter than 8
/// bytes or is not exactly ItemBytes of what it names.
inline bool ReadItem(const std::vector<std::uint8_t>& b, ItemId* id) {
  if (b.size() < 8U) {
    return false;
  }
  for (unsigned i = 0; i < 4; ++i) {
    id->serial |= static_cast<std::uint32_t>(b[i]) << (8U * i),
        id->n |= static_cast<std::uint32_t>(b[4U + i]) << (8U * i);
  }
  return b == ItemBytes(id->serial, id->n);
}

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_STREAM_ITEMS_H_
