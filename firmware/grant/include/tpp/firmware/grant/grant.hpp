// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/grant/include/tpp/firmware/grant/grant.hpp grant.hpp: the bytes of a
 * feature grant (docs/grants.md, runtime-cpp#29), their fields, and the checks of the
 * table "What is refused" in its order. Version 1: 128 bytes, Ed25519 only.
 * @ingroup fw_grant */
#ifndef TPP_FIRMWARE_GRANT_HPP_
#define TPP_FIRMWARE_GRANT_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/hw_identity.h"
#include "tpp/link.hpp"  // Status of Link

namespace tpp::fw {

/// A grant: the body and the signature.
inline constexpr std::size_t kGrantSize = 128;
/// The signed body.
inline constexpr std::size_t kGrantBodySize = 64;
/// The only version this firmware reads.
inline constexpr std::uint8_t kGrantVersion = 1;
/// sig_alg of Ed25519 (RFC 8032), the number of the update manifest; the only one.
inline constexpr std::uint8_t kGrantEd25519 = 1;
/// What the signature is over, before the body: a grant's signature is never a
/// manifest's.
inline constexpr std::array<char, 21> kGrantContext = {'t', 'p', 'p', '.', 'f', 'i', 'r',
                                                       'm', 'w', 'a', 'r', 'e', '.', 'g',
                                                       'r', 'a', 'n', 't', '.', 'v', '1'};

/// A device id or a product id: 16 bytes.
using GrantId = std::array<std::uint8_t, TPP_HW_DEVICE_ID_SIZE>;

/// The fields of a grant, as its bytes hold them (little endian).
struct GrantFields {
  std::uint8_t version = 0;     ///< 1.
  std::uint8_t sig_alg = 0;     ///< kGrantEd25519.
  std::uint16_t flags = 0;      ///< 0 in version 1.
  std::uint32_t key_id = 0;     ///< Which public key of the device verifies it.
  GrantId device_id{};          ///< The one device it is for.
  GrantId product_id{};         ///< The build family.
  std::uint32_t serial = 0;     ///< Its number for this device; a later one is larger.
  std::uint64_t features = 0;   ///< Bit i is feature i.
  std::uint64_t not_after = 0;  ///< 0 in version 1.
  std::uint32_t reserved = 0;   ///< 0.
};

/// The factory id of this chip (tpp_hw_device_id): the device_id that GrantSelf needs.
/// @return the id, or Io when the chip cannot say
link::Result<GrantId> ChipDeviceId();

/// Reads the fields of the 128 bytes of a grant. @param bytes the grant @return its
/// fields
GrantFields DecodeGrant(std::span<const std::byte, kGrantSize> bytes);

/// What the signature check found.
enum class GrantSig : std::uint8_t {
  Good,        ///< sig is the signature of msg by key key_id.
  UnknownKey,  ///< The device has no Ed25519 key key_id.
  Bad,         ///< It does not verify.
};

/// Checks an Ed25519 signature with the public key key_id of the device. The application
/// supplies it (the device holds public keys only); this library writes no cryptography.
using GrantVerify = GrantSig (*)(void* ctx, std::uint32_t key_id,
                                 std::span<const std::byte> msg,
                                 std::span<const std::byte, 64> sig);

/// What a device knows to check a grant with.
struct GrantSelf {
  GrantId device_id{};           ///< This device (tpp_hw_device_id).
  GrantId product_id{};          ///< This build family, as in the update manifest.
  GrantVerify verify = nullptr;  ///< The signature check.
  void* verify_ctx = nullptr;    ///< Passed to verify.
};

/// The answer to a grant: the status of CreateGrant and its reason (link#14).
struct GrantVerdict {
  link::Rpc answer = link::Rpc::Ok;  ///< Ok, or why it was refused.
  const char* reason = "";           ///< The short reason; "" when Ok.
  bool same = false;  ///< Ok because the kept grant has these bytes: nothing to write.
};

/// Checks a grant in the order of docs/grants.md: size, version, flags, not_after and
/// reserved, algorithm, key, signature, device and product, then the serial against the
/// kept grant.
/// @param bytes the grant as received @param self what the device knows @param kept the
/// kept grant, or empty @return Ok (same when it equals the kept one), or the refusal
GrantVerdict CheckGrant(std::span<const std::byte> bytes, const GrantSelf& self,
                        std::span<const std::byte> kept);

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_GRANT_HPP_
