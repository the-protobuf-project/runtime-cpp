// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/grant/tests/grant_rig.hpp grant_rig.hpp: grants for the tests, made and
 * "signed" with a stand-in for Ed25519: the signature check is the application's, so the
 * tests check what the library gives it (the context and the body) and what it does with
 * the answer, and no cryptography. @ingroup fw_grant */
#ifndef TPP_FIRMWARE_GRANT_RIG_HPP_
#define TPP_FIRMWARE_GRANT_RIG_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/firmware/grant/grant.hpp"
#include "tpp/hw_sim_identity.hpp"

namespace grant_test {

using Bytes = std::array<std::byte, tpp::fw::kGrantSize>;  ///< A grant.

inline constexpr std::uint32_t kKey = 7;  ///< The one key the stand-in knows.
/// The product of the tests.
inline constexpr tpp::fw::GrantId kProduct = {0x70, 0x72, 0x6f, 0x64};

/// The stand-in signature of msg: each byte i is the sum of the bytes of msg at i, i +
/// 64,
/// ..., plus i. @param msg the message @return the 64 bytes
inline std::array<std::byte, 64> Sign(std::span<const std::byte> msg) {
  std::array<std::uint8_t, 64> s{};
  for (std::size_t i = 0; i < s.size(); ++i) {
    s[i] = static_cast<std::uint8_t>(i);
  }
  for (std::size_t i = 0; i < msg.size(); ++i) {
    s[i % 64] =
        static_cast<std::uint8_t>(s[i % 64] + std::to_integer<std::uint8_t>(msg[i]));
  }
  std::array<std::byte, 64> out{};
  for (std::size_t i = 0; i < out.size(); ++i) {
    out[i] = static_cast<std::byte>(s[i]);
  }
  return out;
}

/// The stand-in check: key kKey only, and a message that is the context and a body.
/// @param ctx counts the calls when not null @param key_id the key @param msg the message
/// @param sig the signature @return Good, UnknownKey or Bad
inline tpp::fw::GrantSig Verify(void* ctx, std::uint32_t key_id,
                                std::span<const std::byte> msg,
                                std::span<const std::byte, 64> sig) {
  if (ctx != nullptr) {
    ++*static_cast<int*>(ctx);
  }
  if (key_id != kKey) {
    return tpp::fw::GrantSig::UnknownKey;
  }
  const auto& c = tpp::fw::kGrantContext;
  bool good = msg.size() == c.size() + tpp::fw::kGrantBodySize;
  for (std::size_t i = 0; good && i < c.size(); ++i) {
    good = msg[i] == static_cast<std::byte>(c[i]);
  }
  const auto want = Sign(msg);
  for (std::size_t i = 0; good && i < want.size(); ++i) {
    good = sig[i] == want[i];
  }
  return good ? tpp::fw::GrantSig::Good : tpp::fw::GrantSig::Bad;
}

/// What the tests' device knows: the simulated chip's id now (ChipDeviceId) and the
/// stand-in check. @param calls counts the checks when not null @return the device
inline tpp::fw::GrantSelf Self(int* calls = nullptr) {
  const auto id = tpp::fw::ChipDeviceId();
  return tpp::fw::GrantSelf{.device_id = id.ok() ? id.value() : tpp::fw::GrantId{},
                            .product_id = kProduct,
                            .verify = Verify,
                            .verify_ctx = calls};
}

/// Writes n little-endian bytes of v at off. @param b the grant @param off where
/// @param n how many @param v the number
inline void Put(Bytes& b, std::size_t off, std::size_t n, std::uint64_t v) {
  for (std::size_t i = 0; i < n; ++i) {
    b[off + i] = static_cast<std::byte>((v >> (8 * i)) & 0xffu);
  }
}

/// Signs the body of b again, after a test changed it. @param b the grant
inline void Resign(Bytes& b) {
  std::array<std::byte, tpp::fw::kGrantContext.size() + tpp::fw::kGrantBodySize> msg{};
  for (std::size_t i = 0; i < tpp::fw::kGrantContext.size(); ++i) {
    msg[i] = static_cast<std::byte>(tpp::fw::kGrantContext[i]);
  }
  for (std::size_t i = 0; i < tpp::fw::kGrantBodySize; ++i) {
    msg[tpp::fw::kGrantContext.size() + i] = b[i];
  }
  const auto sig = Sign(msg);
  for (std::size_t i = 0; i < sig.size(); ++i) {
    b[tpp::fw::kGrantBodySize + i] = sig[i];
  }
}

/// A good grant for the tests' device. @param serial its serial @param features its bits
/// @return the 128 bytes
inline Bytes Make(std::uint32_t serial, std::uint64_t features) {
  Bytes b{};
  Put(b, 0, 1, tpp::fw::kGrantVersion);
  Put(b, 1, 1, tpp::fw::kGrantEd25519);
  Put(b, 4, 4, kKey);
  for (std::size_t i = 0; i < 16; ++i) {
    b[8 + i] = static_cast<std::byte>(tpp::fw::sim::kTestDeviceId[i]);
    b[24 + i] = static_cast<std::byte>(kProduct[i]);
  }
  Put(b, 40, 4, serial);
  Put(b, 44, 8, features);
  Resign(b);
  return b;
}

}  // namespace grant_test

#endif  // TPP_FIRMWARE_GRANT_RIG_HPP_
