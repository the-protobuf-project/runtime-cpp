// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/cpp/security.hpp
 * The protection of a link in the C++ layer: Security (what Config carries), Lost (why a session ended) and Refusal (why a handshake was refused).
 * Spec section 10 and docs/security.md. Config::security needs a build with --//link:security=true; the types themselves are always there.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_SECURITY_HPP_
#define TPP_LINK_CPP_SECURITY_HPP_

#include <cstdint>

#include "tpp/link.h"
#include "tpp/link/security.h"

namespace tpp::link {

/**
 * What a link needs to protect its session (spec.md section 10, api.md and docs/security.md): the crypto interface, the pre-shared keys and the key_id of its own handshakes.
 * The link is then required: it never sends or accepts a plain SETUP, message, PING or CLOSE, and it is OPEN only after both sides proved the key. It needs a build with
 * --//link:security=true and Limits::secure; a link whose Config has a crypto interface and whose Limits are not secure, or the reverse, or a build without the option, is not
 * initialised (status()), so it never runs unprotected. Link keeps no key.
 */
struct Security {
  /// The crypto interface (tpp/link/security.h); not copied, it must outlive the link. Null: this link is not protected.
  const tpp_link_crypto* crypto = nullptr;
  /** Writes the 32-byte pre-shared key of key_id to key and returns TPP_LINK_OK, or returns TPP_LINK_E_NOT_FOUND; Link never stores or logs it. */
  std::int32_t (*key_for)(void* user, std::uint32_t key_id, std::uint8_t key[32]) = nullptr;
  void* user = nullptr;      ///< Passed to key_for.
  std::uint32_t key_id = 0;  ///< The key_id of this side's own handshakes (it is the initiator when its nonce is the larger), 0..255.
};

/** Why a session was lost (TPP_LINK_LOST_*): the arg of Ev::Lost. */
enum class Lost : std::uint32_t {                // NOLINT(performance-enum-size): the width of the C ABI
  Retries = TPP_LINK_LOST_RETRIES,               ///< An acknowledged packet used up its retries.
  Close = TPP_LINK_LOST_CLOSE,                   ///< The peer closed.
  PeerRestart = TPP_LINK_LOST_PEER_RESTART,      ///< The peer started again.
  TransportDown = TPP_LINK_LOST_TRANSPORT_DOWN,  ///< The transport went down.
  SetupTimeout = TPP_LINK_LOST_SETUP_TIMEOUT,    ///< ESTABLISHED but not OPEN after setup_timeout_ms (a refused handshake ends here).
  Mtu = TPP_LINK_LOST_MTU,                       ///< The unit size fell below the packet size of a message in flight (or below 41 on a protected link).
  /// The counter of the sender was used up, or the crypto interface failed to seal: a protected link never sends the packet plain.
  Security = TPP_LINK_LOST_SECURITY,
};

/** Why a handshake was refused (the final ACK status of spec.md section 3.3): the arg of Ev::SecurityRefused. */
enum class Refusal : std::uint32_t {  // NOLINT(performance-enum-size): the width of the C ABI
  TooLarge = 2,                       ///< The usable unit size is below 41, or a SECURE message is too large.
  UnknownId = 3,                      ///< No key for the key_id.
  Unsupported = 4,                    ///< An unknown suite, or the crypto interface of a side failed (spec.md section 10.3).
  Malformed = 7,                      ///< A SECURE message of the wrong length.
  Auth = TPP_LINK_STATUS_AUTH,        ///< The key or the HELLO bytes differ, or X25519 was rejected.
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_SECURITY_HPP_
