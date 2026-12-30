// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/crypto/include/tpp/firmware/crypto/encryption.hpp
 * Turns Link's own protection on for a device with one pre-shared key: `Config::security
 * = Encrypted(key)`, with `Limits::secure = true`. The design of that protection has had
 * no independent review (docs/security.md). Without TPP_LINK_SECURITY=1 for the whole
 * build, Link refuses to build the link.
 * @ingroup fw_crypto */
#ifndef TPP_FIRMWARE_ENCRYPTION_HPP_
#define TPP_FIRMWARE_ENCRYPTION_HPP_

#include <algorithm>
#include <cstdint>

#include "tpp/firmware/crypto/crypto.h"
#include "tpp/link.hpp"

namespace tpp::fw {

/** The key of a link: its number, which both sides must use, and its 32 bytes. */
struct LinkKey {
  std::uint32_t id = 0;                 ///< 0 to 255.
  const std::uint8_t* bytes = nullptr;  ///< 32 bytes, which must outlive the link.
};

namespace detail {
/** What Link asks for the key of id: that of the LinkKey behind user, or
 * TPP_LINK_E_NOT_FOUND for every other number. @param user the LinkKey @param id the key
 * id @param out receives the 32 bytes of the key @return TPP_LINK_OK, or
 * TPP_LINK_E_NOT_FOUND */
inline std::int32_t KeyOf(void* user, std::uint32_t id,
                          std::uint8_t out[TPP_LINK_KEY_BYTES]) {
  const LinkKey& key = *static_cast<const LinkKey*>(user);
  if (id != key.id || key.bytes == nullptr) {
    return TPP_LINK_E_NOT_FOUND;
  }
  std::copy_n(key.bytes, TPP_LINK_KEY_BYTES, out);
  return TPP_LINK_OK;
}
}  // namespace detail

/** The protection of a link with this one key, from the crypto library of the platform.
 * key must outlive the link. @param key the key, which must outlive the link @return the
 * protection of the link */
inline link::Security Encrypted(const LinkKey& key) {
  return {.crypto = tpp_fw_crypto(),
          .key_for = &detail::KeyOf,
          .user = const_cast<LinkKey*>(&key),
          .key_id = key.id};
}

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_ENCRYPTION_HPP_
