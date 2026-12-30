// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/rig.h A rig for the session tests: one link with a clock, a
 * nonce queue, a recorded event list and packet builders (spec.md 3.4, 4.3, 4.4).
 * @ingroup link_tests */
#ifndef TPP_TESTS_SESSION_RIG_H_
#define TPP_TESTS_SESSION_RIG_H_

#include <cstdint>
#include <deque>
#include <functional>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/support/counters.h"
#include "tpp/link.h"
#include "tpp/link/frame/cobs.h"
#include "tpp/link/frame/crc32.h"

namespace tpp_test {

/// Transport facts of a BLE GATT binding: whole units, integrity, ordered and reliable.
/// Nothing is added by Link.
constexpr std::uint32_t kBle = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY |
                               TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;
/// A byte stream with its own CRC and framing needs: ordered and reliable only (the
/// framing of section 4.4 applies).
constexpr std::uint32_t kStream = TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;
/// Whole units without integrity: the CRC-32 trailer of section 4.3 applies, no COBS.
constexpr std::uint32_t kRaw = TPP_LINK_T_BOUNDARIES;
/// The codec list of the rig.
inline const std::uint8_t kCodecs[1] = {TPP_LINK_CODEC_PROTOBUF};

/// A byte string.
using Bytes = std::vector<std::uint8_t>;

/// One event the application was told of.
struct Seen {
  /// The TPP_LINK_EV_* code.
  std::uint32_t code;
  /// The argument of the event.
  std::int32_t arg;
};

/// A HELLO packet (spec.md section 3.4) as bytes, without any trailer. Defaults: a BLE
/// link (RELIABLE, packet 244).
inline Bytes Hello(std::uint32_t mine, std::uint32_t echo, bool e = false,
                   std::uint8_t versions = 0x11, std::uint16_t max_packet = 244,
                   std::uint8_t caps = 1) {
  Bytes b = {static_cast<std::uint8_t>(e ? 0x01 : 0x00), versions};
  for (std::uint32_t v : {mine, echo}) {
    for (int i = 0; i < 4; ++i) {
      b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
    }
  }
  const Bytes tail = {static_cast<std::uint8_t>(max_packet),
                      static_cast<std::uint8_t>(max_packet >> 8),
                      0x00,
                      0x04,
                      0x08,
                      caps,
                      0x00,
                      0x00};
  b.insert(b.end(), tail.begin(), tail.end());
  return b;
}

/// The CRC-32 trailer (little endian) with the nonce-pair prefix: the sender's nonce
/// first, then the receiver's.
inline Bytes WithCrc(Bytes packet, std::uint32_t first, std::uint32_t second) {
  std::uint32_t crc = 0;
  (void)tpp_link_crc32_packet(first, second, packet.data(),
                              static_cast<std::uint32_t>(packet.size()), &crc);
  for (int i = 0; i < 4; ++i) {
    packet.push_back(static_cast<std::uint8_t>(crc >> (8 * i)));
  }
  return packet;
}

/// COBS of the bytes and the closing 00; with lead set a 00 is put in front.
inline Bytes Frame(const Bytes& unit, bool lead = false) {
  Bytes out(unit.size() + unit.size() / 254 + 3);
  std::uint32_t n = 0;
  (void)tpp_link_cobs_encode(unit.data(), static_cast<std::uint32_t>(unit.size()),
                             out.data(), static_cast<std::uint32_t>(out.size()), &n);
  out.resize(n);
  out.push_back(0x00);
  if (lead) {
    out.insert(out.begin(), 0x00);
  }
  return out;
}

/// One link with a clock, a nonce queue and a recorded event list.
class Rig {
 public:
  /// Builds the link; check ok(). With source false the configuration has no nonce source
  /// (NULL).
  explicit Rig(std::uint32_t flags = kBle, std::uint32_t mtu = 20, bool source = true) {
    cfg_.struct_size = sizeof(cfg_);
    cfg_.abi_version = TPP_LINK_ABI_VERSION;
    cfg_.codecs = kCodecs;
    cfg_.codecs_len = 1;
    cfg_.transport_flags = flags;
    cfg_.max_packet = 244;
    cfg_.mtu = mtu;
    cfg_.user = this;
    cfg_.nonce = source ? &Rig::Nonce : nullptr;
    cfg_.on_event = &Rig::OnEvent;
    mem_.assign((tpp_link_state_size(&cfg_) + 7U) / 8U + 1U, 0U);
    rc_ = tpp_link_init(mem_.data(), tpp_link_state_size(&cfg_), &cfg_, &link_);
  }
  /// Releases the link.
  ~Rig() {
    (void)tpp_link_deinit(link_);
  }
  /// Not copyable.
  Rig(const Rig&) = delete;
  /// Not assignable.
  Rig& operator=(const Rig&) = delete;
  /// The link.
  tpp_link* l() {
    return link_;
  }
  /// True when the link was initialised.
  bool ok() const {
    return rc_ == TPP_LINK_OK;
  }

  /// Starts the handshake with nonce.
  void Up(std::uint32_t nonce = 0x11223344U) {
    EXPECT_EQ(tpp_link_transport_up(l(), nonce, now), TPP_LINK_OK);
  }
  /// Gives the link a unit.
  std::int32_t Rx(const Bytes& unit) {
    return tpp_link_receive(l(), unit.data(), static_cast<std::uint32_t>(unit.size()),
                            now);
  }

  /// The next unit, or empty when nothing is to be sent now.
  Bytes Take() {
    Bytes out(600);
    std::uint32_t n = 0;
    EXPECT_EQ(tpp_link_poll_send(l(), out.data(), static_cast<std::uint32_t>(out.size()),
                                 &n, now),
              TPP_LINK_OK);
    out.resize(n);
    return out;
  }
  /// One counter.
  std::uint32_t Count(std::uint32_t tpp_link_counters::* field) {
    tpp_link_counters c = {};
    c.struct_size = sizeof(c);
    c.abi_version = TPP_LINK_ABI_VERSION;
    EXPECT_EQ(tpp_link_get_counters(l(), &c), TPP_LINK_OK);
    return c.*field;
  }
  /// The session state.
  std::uint32_t State() {
    return tpp_link_get_state(l());
  }
  /// How many events with code were reported.
  std::uint32_t Events(std::uint32_t code) const {
    std::uint32_t n = 0;
    for (const Seen& s : seen) {
      n += s.code == code ? 1U : 0U;
    }
    return n;
  }
  /// Both sides' HELLOs of a handshake in which this side's peer is 0xA1B2C3D4: this side
  /// is ESTABLISHED afterwards.
  void Establish(std::uint32_t mine = 0x11223344U, std::uint32_t peer = 0xA1B2C3D4U) {
    Up(mine);
    (void)Take();
    EXPECT_EQ(Rx(Hello(peer, mine)), TPP_LINK_OK);
  }

  /// The clock in milliseconds.
  std::uint64_t now = 1000;
  /// The nonces the nonce source returns, in order.
  std::deque<std::uint32_t> nonces;
  /// The events, in order.
  std::vector<Seen> seen;
  /// How many times the core asked the nonce source.
  std::uint32_t asked = 0;
  /// Runs inside every event callback (to call the link from a callback); empty by
  /// default.
  std::function<void()> in_event;

 private:
  /// The nonce source: the next of nonces.
  static std::uint32_t Nonce(void* u) {
    Rig* r = static_cast<Rig*>(u);
    ++r->asked;
    if (r->nonces.empty()) {
      return 0;
    }
    const std::uint32_t n = r->nonces.front();
    r->nonces.pop_front();
    return n;
  }
  /// Records an event.
  static void OnEvent(void* u, const tpp_link_event* e) {
    Rig* r = static_cast<Rig*>(u);
    r->seen.push_back({e->code, e->arg});
    if (r->in_event) {
      r->in_event();
    }
  }

  /// The configuration.
  tpp_link_config cfg_ = {};
  /// The caller memory of the link.
  std::vector<std::uint64_t> mem_;
  /// The link.
  tpp_link* link_ = nullptr;
  /// The result of tpp_link_init.
  std::int32_t rc_ = 0;
};

}  // namespace tpp_test

#endif  // TPP_TESTS_SESSION_RIG_H_
