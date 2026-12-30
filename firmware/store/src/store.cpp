// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/store/src/store.cpp store.cpp: the record around a stored value, and
 * what happens when it cannot be read. @ingroup fw_store */
#include "tpp/firmware/store/store.hpp"

#include <algorithm>
#include <cstring>

namespace tpp::fw {
namespace {
constexpr std::uint32_t kHead = 2;  ///< Version and length.
constexpr std::uint32_t kTail = 4;  ///< The CRC.
static_assert(Store::kMaxValue + kHead + kTail == TPP_HW_STORE_VALUE_MAX,
              "a full record is the largest value of the chip");

/// Writes v at p, the low byte first. @param p where it goes @param v the number
void Put32(std::byte* p, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    p[i] = static_cast<std::byte>((v >> (8 * i)) & 0xFFu);
  }
}

/// Reads up to 4 bytes, the low byte first. @param in the bytes @return the number
std::uint32_t Get32(std::span<const std::byte> in) {
  std::uint32_t v = 0;
  for (std::size_t i = 0; i < in.size() && i < 4; ++i) {
    v |= std::to_integer<std::uint32_t>(in[i]) << (8 * i);
  }
  return v;
}

/// Makes the record of value in out, which holds TPP_HW_STORE_VALUE_MAX bytes; its size.
/// @param value the value @param out where the record is made
/// @return the size of the record
std::uint32_t MakeRecord(std::span<const std::byte> value, std::byte* out) {
  const auto n = static_cast<std::uint32_t>(value.size());
  out[0] = std::byte{Store::kRecordVersion};
  out[1] = static_cast<std::byte>(n);
  if (n != 0) {
    std::memcpy(out + kHead, value.data(), n);
  }
  Put32(out + kHead + n, Crc32({out, kHead + n}));
  return kHead + n + kTail;
}
/// True when the chip has exactly this record under key. @param key the key @param record
/// the record @param size its size @return true when it has
bool Has(std::uint32_t key, const std::byte* record, std::uint32_t size) {
  std::byte now[TPP_HW_STORE_VALUE_MAX];
  std::uint32_t len = sizeof now;
  return tpp_hw_store_get(key, now, &len) == TPP_LINK_OK && len == size &&
         std::memcmp(now, record, size) == 0;
}
}  // namespace

std::uint32_t Crc32(std::span<const std::byte> bytes) {
  std::uint32_t c = 0xFFFFFFFFu;
  for (const std::byte b : bytes) {
    c ^= std::to_integer<std::uint32_t>(b);
    for (int i = 0; i < 8; ++i) {
      c = (c >> 1) ^ ((c & 1u) != 0 ? 0xEDB88320u : 0u);
    }
  }
  return ~c;
}

link::Status Store::fail(std::int32_t code) {
  ++failures_;
  last_ = link::Status::from_c(code);
  return last_;
}

Loaded Store::load(std::uint32_t key, std::span<std::byte> out) {
  std::byte raw[TPP_HW_STORE_VALUE_MAX];
  std::uint32_t len = sizeof raw;
  const std::int32_t rc = tpp_hw_store_get(key, raw, &len);
  if (rc == TPP_LINK_E_NOT_FOUND) {
    return {Found::Nothing, 0};
  }
  if (rc != TPP_LINK_OK) {
    (void)fail(rc);
    return {Found::Failed, 0};
  }
  // A later format may lay everything behind the first byte out in another way, so the
  // version is looked at first and such a record is no failure.
  if (len != 0 && std::to_integer<std::uint8_t>(raw[0]) > kRecordVersion &&
      len > kHead + kTail &&
      Get32({raw + len - kTail, kTail}) == Crc32({raw, len - kTail})) {
    return {Found::Newer, 0};
  }
  const std::uint32_t n =
      len >= kHead + kTail ? std::to_integer<std::uint32_t>(raw[1]) : 0;
  if (len != kHead + n + kTail || raw[0] != std::byte{kRecordVersion} ||
      Get32({raw + kHead + n, kTail}) != Crc32({raw, kHead + n})) {
    ++failures_;
    return {Found::Damaged, 0};
  }
  const std::size_t take = std::min<std::size_t>(n, out.size());
  if (take != 0) {
    std::memcpy(out.data(), raw + kHead, take);
  }
  return {Found::Value, n};
}

link::Status Store::save(std::uint32_t key, std::span<const std::byte> value) {
  if (value.size() > kMaxValue) {
    return link::Status::TooLarge;
  }
  std::byte next[TPP_HW_STORE_VALUE_MAX];
  const std::uint32_t size = MakeRecord(value, next);
  if (Has(key, next, size)) {
    return link::Status();
  }
  const std::int32_t rc = tpp_hw_store_put(key, next, size);
  if (rc == TPP_LINK_OK) {
    return link::Status();
  }
  const link::Status st = fail(rc);
  return Has(key, next, size) ? link::Status()
                              : st;  // the error may have come after the value
}

link::Status Store::erase(std::uint32_t key) {
  const std::int32_t rc = tpp_hw_store_erase(key);
  if (rc == TPP_LINK_OK) {
    return link::Status();
  }
  const link::Status st = fail(rc);
  return look(key) == Found::Nothing ? link::Status() : st;
}

link::Status Store::erase_range(std::uint32_t first, std::uint32_t last) {
  while (first <=
         last) {  // the key goes up each time, so this ends whatever the chip says
    std::uint32_t key = last;
    const std::int32_t rc = tpp_hw_store_next(first, last, &key);
    if (rc == TPP_LINK_E_NOT_FOUND) {
      break;
    }
    if (rc != TPP_LINK_OK) {
      return fail(rc);
    }
    if (const link::Status st = erase(key); !st.ok()) {
      return st;
    }
    first = key + 1;
  }
  return link::Status();
}

Found Store::look_range(std::uint32_t first, std::uint32_t last) const {
  std::uint32_t key = 0;
  const std::int32_t rc = tpp_hw_store_next(first, last, &key);
  if (rc == TPP_LINK_E_NOT_FOUND) {
    return Found::Nothing;
  }
  return rc == TPP_LINK_OK ? Found::Value : Found::Failed;
}

Found Store::look(std::uint32_t key) const {
  std::byte first;
  std::uint32_t len =
      sizeof first;  // too small for a record: the chip says so, and that is a yes
  const std::int32_t rc = tpp_hw_store_get(key, &first, &len);
  if (rc == TPP_LINK_E_NOT_FOUND) {
    return Found::Nothing;
  }
  return rc == TPP_LINK_OK || rc == TPP_LINK_E_BUFFER_TOO_SMALL ? Found::Value
                                                                : Found::Failed;
}

Found Store::load_number(std::uint32_t key, std::uint32_t& value) {
  std::byte b[4]{};
  const Loaded got = load(key, b);
  if (got.ok() && got.size <= sizeof b) {
    value = Get32(b);
  }
  return got.found;
}

std::uint32_t Store::load_u32(std::uint32_t key, std::uint32_t fallback) {
  (void)load_number(key, fallback);
  return fallback;
}

link::Status Store::save_u32(std::uint32_t key, std::uint32_t value) {
  std::byte b[4];
  Put32(b, value);
  return save(key, b);
}

}  // namespace tpp::fw
