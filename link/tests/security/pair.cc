// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/pair.cc pair.cc: two links of the core on a wire that a test
 * can read and change (pair.h). @ingroup link_tests */
#include "pair.h"

namespace tpp_sec {
namespace {

/// A key of the bytes first, first + step, first + 2 step and on.
Key seq(uint8_t first, uint8_t step) {
  Key k{};
  for (size_t i = 0; i < k.size(); i++) {
    k[i] = static_cast<uint8_t>(first + step * i);
  }
  return k;
}

}  // namespace

/// The ephemeral private key of Alice in RFC 7748 section 6.1.
Key alice() {
  return {0x77, 0x07, 0x6d, 0x0a, 0x73, 0x18, 0xa5, 0x7d, 0x3c, 0x16, 0xc1,
          0x72, 0x51, 0xb2, 0x66, 0x45, 0xdf, 0x4c, 0x2f, 0x87, 0xeb, 0xc0,
          0x99, 0x2a, 0xb1, 0x77, 0xfb, 0xa5, 0x1d, 0xb9, 0x2c, 0x2a};
}
/// The ephemeral private key of Bob in RFC 7748 section 6.1.
Key bob() {
  return {0x5d, 0xab, 0x08, 0x7e, 0x62, 0x4a, 0x8a, 0x4b, 0x79, 0xe1, 0x7f,
          0x8b, 0x83, 0x80, 0x0e, 0xe6, 0x6f, 0x3b, 0xb1, 0x29, 0x26, 0x18,
          0xb6, 0xfd, 0x1c, 0x2f, 0x8b, 0x27, 0xff, 0x88, 0xe0, 0xeb};
}

/// Two sides with the same key and nonces such that B is the initiator; the crypto of A
/// gets Bob's ephemeral key and that of B Alice's.
Pair::Pair(bool a_secure, bool b_secure, uint32_t mtu_a, uint32_t mtu_b)
    : a(0x11223344u, mtu_a, a_secure, seq(0, 1)),
      b(0xA1B2C3D4u, mtu_b, b_secure, seq(0, 1)) {
  a.crypto.push(bob());
  b.crypto.push(alice());
}

/// Transport up on both sides (A first), then pump.
void Pair::up() {
  (void)tpp_link_transport_up(a.link, 0x11223344u, now);
  (void)tpp_link_transport_up(b.link, 0xA1B2C3D4u, now);
  pump();
}

/// Carries units both ways, through the hook, until none is left (at most 400 rounds).
void Pair::pump() {
  const Side* s[2] = {&a, &b};
  for (int round = 0; round < 400; round++) {
    bool moved = false;
    for (int from = 0; from < 2; from++) {
      uint8_t buf[512];
      uint32_t n = 0;
      for (int i = 0;
           i < 1000 &&
           tpp_link_poll_send(s[from]->link, buf, sizeof buf, &n, now) == TPP_LINK_OK &&
           n > 0;
           i++) {
        Unit u(buf, buf + n);
        log.emplace_back(from, u);
        moved = true;
        if (!hook || hook(from, u)) {
          (void)tpp_link_receive(s[1 - from]->link, u.data(),
                                 static_cast<uint32_t>(u.size()), now);
        }
        n = 0;
      }
    }
    if (!moved) {
      return;
    }
  }
}

/// Moves the clock by ms, ticks both sides and pumps.
void Pair::advance(uint64_t ms) {
  now += ms;
  (void)tpp_link_tick(a.link, now);
  (void)tpp_link_tick(b.link, now);
  pump();
}

/// True when both sides are OPEN.
bool Pair::open() const {
  return tpp_link_get_state(a.link) == TPP_LINK_STATE_OPEN &&
         tpp_link_get_state(b.link) == TPP_LINK_STATE_OPEN;
}

/// Counts the plain units that side from sent and a required side may not send plain:
/// DATA other than SECURE, and an ACK of a channel above 0.
int Pair::leaks(int from) const {
  int n = 0;
  for (const auto& e : log) {
    const Unit& u = e.second;
    const unsigned type = (u[0] >> 4) & 3u;
    n += (e.first == from && !is_sealed(u) &&
          ((type == 1 && !is_secure(u)) || (type == 2 && (u[1] >> 4) != 0)))
             ? 1
             : 0;
  }
  return n;
}
/// The index-th unit that side from sent (before the hook); empty when there is none.
Unit Pair::sent(int from, size_t index) const {
  for (const auto& e : log) {
    if (e.first == from && index-- == 0) {
      return e.second;
    }
  }
  return {};
}

}  // namespace tpp_sec
