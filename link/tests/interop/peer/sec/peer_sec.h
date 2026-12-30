// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/sec/peer_sec.h The protection of a peer's link
 * (docs/security.md, the README of this folder, "Protected peers"): one pre-shared key
 * and its key_id, given on the command line of the peer. @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_PEER_SEC_H_
#define TPP_HOST_INTEROP_PEER_SEC_H_

#include <cstdint>
#include <string>
#include <vector>

#include "tpp/link.h"
#include "tpp/link/security.h"

namespace tpp_interop {

/// What the options --key, --key-id and --wrong-key of a peer give: with on, the link is
/// a required side (spec.md section 10.2).
struct PeerSecurity {
  /// True when --key was given.
  bool on = false;
  /// The pre-shared key (--key, 64 hex digits; --wrong-key flips its first bit) and its
  /// key_id (--key-id, 0..255, default 0).
  std::uint8_t key[32] = {};
  /// The key_id of the key; the peer has no other.
  std::uint32_t key_id = 0;
  /// The crypto interface of this build, set by the peer (ProviderCrypto).
  const tpp_link_crypto* crypto = nullptr;
};

/// The crypto interface that this binary was built with: the host test provider
/// (link/tests/security/provider), or null in a build without it (the peer then refuses
/// --key). Defined by peer_crypto_none.cc or peer_crypto_mbed.cc.
const tpp_link_crypto* ProviderCrypto();

/// Parses the key option: key_hex is 64 hex digits; false for anything else. Sets key
/// only.
bool ParseKey(const std::string& key_hex, PeerSecurity* s);

/// Makes the link l a required side with the key of s and a scratch buffer kept in
/// scratch (max_packet is the link's packet size): the C result (TPP_LINK_E_UNSUPPORTED
/// in a build without the option TPP_LINK_SECURITY).
std::int32_t EnableSecurity(tpp_link* l, const PeerSecurity& s, std::uint32_t max_packet,
                            std::vector<std::uint8_t>* scratch);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_PEER_SEC_H_
