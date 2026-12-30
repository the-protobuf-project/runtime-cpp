// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/rig/security_rig.hpp The helpers of security_test.cc: the limits
 * of a protected and a plain link, the key lookup of one side, a seal that can be made to
 * fail, a protected Config, the count of packets a protected side sent plain, and a
 * record of events. @ingroup link_tests */
#ifndef TPP_LINK_TESTS_CPP_RIG_SECURITY_RIG_HPP_
#define TPP_LINK_TESTS_CPP_RIG_SECURITY_RIG_HPP_

#include <algorithm>
#include <cstring>

#include "provider.h"
#include "link/tests/cpp/rig/rig.hpp"

namespace tpp_test {

/// The limits of a protected link.
constexpr Limits kSec{.max_packet = 244,
                      .mtu = 244,
                      .channels = 4,
                      .max_message = 256,
                      .rx_slots = 2,
                      .tx_slots = 2,
                      .max_calls = 2,
                      .handlers = 4,
                      .secure = true};
/// The limits of a plain link.
constexpr Limits kPlain{.max_packet = 244,
                        .mtu = 244,
                        .channels = 4,
                        .max_message = 256,
                        .rx_slots = 2,
                        .tx_slots = 2,
                        .max_calls = 2,
                        .handlers = 4};
/// An acknowledged topic.
constexpr Topic<Blob> kNews{.id = 32, .channel = 1, .acknowledged = true};

/// The key lookup of one side: key_id 1 only.
struct Keys {
  std::uint8_t key[32];  ///< The key of key_id 1.
  bool has = true;       ///< False: the lookup finds no key.
};

/// The key lookup: key_id 1 only. @param user the Keys @param id the key id @param out
/// receives the key @return TPP_LINK_OK or TPP_LINK_E_NOT_FOUND
inline std::int32_t KeyFor(void* user, std::uint32_t id, std::uint8_t out[32]) {
  const Keys& k = *static_cast<const Keys*>(user);
  if (id != 1 || !k.has) {
    return TPP_LINK_E_NOT_FOUND;
  }
  std::memcpy(out, k.key, 32);
  return TPP_LINK_OK;
}

inline bool g_seal_fails = false;  ///< the failing library of the loss test
/// The seal of the host provider, or a failure while g_seal_fails is set. @return the
/// result of the seal
inline std::int32_t Seal(void*, const std::uint8_t* k, const std::uint8_t* n,
                         const std::uint8_t* ad, std::uint32_t al, const std::uint8_t* in,
                         std::uint32_t l, std::uint8_t* o) {
  return g_seal_fails ? TPP_LINK_CRYPTO_E_FAIL
                      : tpp_test_crypto()->seal(nullptr, k, n, ad, al, in, l, o);
}

/// A protected Config: the host provider, the keys of this side and key_id 1.
inline Config Secured(Keys& keys, const tpp_link_crypto* crypto = tpp_test_crypto()) {
  Config c = MakeConfig();
  c.security = {.crypto = crypto, .key_for = &KeyFor, .user = &keys, .key_id = 1};
  return c;
}

/// A key made from seed. @param seed the first byte @return the keys
inline Keys MakeKeys(std::uint8_t seed) {
  Keys k{};
  for (std::uint8_t i = 0; i < 32; ++i) {
    k.key[i] = static_cast<std::uint8_t>(seed + 3 * i);
  }
  return k;
}

/// The packets that a protected side may send plain (spec.md section 3.7): HELLOs, SECURE
/// messages and the ACKs of channel 0. Counts the others that are not SEALED.
inline int Leaks(const std::vector<std::vector<std::uint8_t>>& log) {
  int n = 0;
  for (const auto& u : log) {
    const int type = (u[0] >> 4) & 3;
    const bool plain_ok =
        type == 0 || (type == 1 && u[1] == 0x03) || (type == 2 && (u[1] >> 4) == 0);
    n += (u[0] == 0x30 || plain_ok) ? 0 : 1;
  }
  return n;
}

/// The events of one side.
struct Seen {
  std::vector<Event> ev;  ///< Every event, in order.
  /// How many events of code c, and of argument arg when it is not negative. @param c the
  /// code @param arg the argument, or -1 for any @return the count
  int count(Ev c, std::int32_t arg = -1) const {
    return static_cast<int>(std::count_if(ev.begin(), ev.end(), [&](const Event& e) {
      return e.code == c && (arg < 0 || e.arg == arg);
    }));
  }
};

/// Records the events of both sides of p. @param p the pair @param a the record of side a
/// @param b the record of side b
template <class P> void Watch(P& p, Seen& a, Seen& b) {
  p.a.on_event([&a](const Event& e) { a.ev.push_back(e); });
  p.b.on_event([&b](const Event& e) { b.ev.push_back(e); });
}

}  // namespace tpp_test

#endif  // TPP_LINK_TESTS_CPP_RIG_SECURITY_RIG_HPP_
