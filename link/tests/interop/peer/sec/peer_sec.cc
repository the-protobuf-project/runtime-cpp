// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/sec/peer_sec.cc The protection of a peer's link; see
 * peer_sec.h. @ingroup link_tests */
#include "link/tests/interop/peer/sec/peer_sec.h"

#include <cstring>

#include "link/tests/interop/peer/lp.h"

namespace tpp_interop {
namespace {
#if TPP_LINK_SECURITY
/// The key lookup of the peer: its one key.
std::int32_t KeyFor(void* user, std::uint32_t key_id, std::uint8_t key[32]) {
  const PeerSecurity* s = static_cast<const PeerSecurity*>(user);
  if (key_id != s->key_id) {
    return TPP_LINK_E_NOT_FOUND;
  }
  std::memcpy(key, s->key, 32);
  return TPP_LINK_OK;
}
#endif
}  // namespace

/// Reads a 64-digit hex key into s. @return false when it is not 64 hex digits
bool ParseKey(const std::string& key_hex, PeerSecurity* s) {
  std::vector<std::uint8_t> b;
  if (key_hex.size() != 64U || !FromHex(key_hex, &b)) {
    return false;
  }
  std::memcpy(s->key, b.data(), 32);
  return true;
}

/// Makes l a required side with the key of s and a scratch buffer kept in scratch; the C
/// result (TPP_LINK_E_UNSUPPORTED without TPP_LINK_SECURITY).
// Both are written when security is built in.
// NOLINTBEGIN(misc-const-correctness)
std::int32_t EnableSecurity(tpp_link* l, const PeerSecurity& s, std::uint32_t max_packet,
                            std::vector<std::uint8_t>* scratch) {
  // NOLINTEND(misc-const-correctness)
#if TPP_LINK_SECURITY
  scratch->assign(max_packet > 21U ? max_packet - 21U : 1U, 0U);
  tpp_link_security c = {};
  c.struct_size = sizeof(c);
  c.abi_version = TPP_LINK_SECURITY_ABI_VERSION;
  c.crypto = s.crypto;
  c.user = const_cast<PeerSecurity*>(&s);
  c.key_for = &KeyFor;
  c.scratch = scratch->data();
  c.scratch_len = static_cast<std::uint32_t>(scratch->size());
  c.key_id = s.key_id;
  return tpp_link_security_enable(l, &c);
#else
  (void)l, (void)s, (void)max_packet, (void)scratch;
  return TPP_LINK_E_UNSUPPORTED;
#endif
}

}  // namespace tpp_interop
