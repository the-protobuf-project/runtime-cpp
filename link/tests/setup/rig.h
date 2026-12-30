// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/setup/rig.h A rig for the channel and setup tests: one link with a clock, recorded events and results, hex packet helpers, and the handshake of
 * the vectors (names=3, schema BCA9AFE5, one codec, a BLE binding with 20-byte units) so that a test starts at ESTABLISHED or OPEN. @ingroup link_tests */
#ifndef TPP_TESTS_SETUP_RIG_H_
#define TPP_TESTS_SETUP_RIG_H_

#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/setup/rig_types.h"
#include "link/tests/support/counters.h"
#include "tpp/link.h"

namespace tpp_test {

/// One link with a clock, recorded events and results, and hex packet helpers.
class Rig {
 public:
  /// Builds the link from rc; check ok().
  explicit Rig(const RigConfig& rc = RigConfig()) : rc_(rc) {
    static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U, 0x14BBBE7FU};
    cfg_.struct_size = sizeof(cfg_);
    cfg_.abi_version = TPP_LINK_ABI_VERSION;
    cfg_.codecs = rc.codecs.data();
    cfg_.codecs_len = static_cast<std::uint32_t>(rc.codecs.size());
    cfg_.transport_flags = rc.flags;
    cfg_.max_packet = 244;
    cfg_.mtu = rc.mtu;
    cfg_.frag_window = rc.frag_window;
    cfg_.reassembly_timeout_ms = rc.reassembly_ms;
    cfg_.setup_timeout_ms = rc.setup_timeout_ms;
    cfg_.rx_slots = rc.rx_slots;
    cfg_.names_count = rc.names;
    cfg_.names_digest = kDigests[rc.names < 4 ? rc.names : 3];
    cfg_.names_prefix_digests = rc.names <= 3 ? kDigests : nullptr;
    cfg_.schema_digest = rc.schema;
    cfg_.user = this;
    cfg_.nonce = &Rig::Nonce;
    cfg_.on_event = &Rig::OnEvent;
    mem_.assign((tpp_link_state_size(&cfg_) + 7U) / 8U + 1U, 0U);
    rc_rc_ = tpp_link_init(mem_.data(), tpp_link_state_size(&cfg_), &cfg_, &link_);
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
    return rc_rc_ == TPP_LINK_OK;
  }
  /// Gives the link a unit written as hex.
  std::int32_t Rx(const std::string& hex) {
    return Rx(Hex(hex));
  }
  /// Gives the link a unit.
  std::int32_t Rx(const Bytes& b) {
    return tpp_link_receive(l(), b.data(), static_cast<std::uint32_t>(b.size()), now);
  }
  // The next unit as hex ("-" when nothing is to be sent now), like the vectors write it.
  /// The next unit as hex, "-" when nothing is to be sent now (as the vectors write it).
  std::string Tx() {
    Bytes out(600);
    std::uint32_t n = 0;
    EXPECT_EQ(tpp_link_poll_send(l(), out.data(), static_cast<std::uint32_t>(out.size()), &n, now), TPP_LINK_OK);
    static const char* d = "0123456789ABCDEF";
    std::string s;
    for (std::uint32_t i = 0; i < n; ++i) {
      s += d[out[i] >> 4];
      s += d[out[i] & 15];
    }
    return n == 0 ? "-" : s;
  }
  // Moves the clock to t (milliseconds) and runs the timers that are due.
  /// Moves the clock to t and runs the timers that are due.
  void At(std::uint64_t t) {
    now = t;
    (void)tpp_link_tick(l(), now);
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
  // The nonce 11223344 and the peer D4C3B2A1: both HELLOs, then this side is ESTABLISHED with its SETUP queued (not yet taken).
  /// Both HELLOs: this side is ESTABLISHED with its SETUP queued, not yet taken.
  void Establish() {
    EXPECT_EQ(tpp_link_transport_up(l(), 0x11223344U, now), TPP_LINK_OK);
    const std::string caps = (rc_.flags & TPP_LINK_T_RELIABLE) != 0 ? "01" : "00";
    const std::string win = std::string(1, '0') + "0123456789ABCDEF"[(rc_.frag_window == 0 ? 8 : rc_.frag_window) & 15];
    EXPECT_EQ(Tx(), "00114433221100000000F4000004" + win + caps + "0300");
    EXPECT_EQ(Rx(PeerHello(false)), TPP_LINK_OK);
    EXPECT_EQ(State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
    EXPECT_EQ(Tx(), "011144332211D4C3B2A1F4000004" + win + caps + "0300");
    EXPECT_EQ(Rx(PeerHello(true)), TPP_LINK_OK);
  }
  // Establish, then the SETUPs of both sides: OPEN.
  /// Establish, then the SETUPs of both sides: OPEN.
  void Open() {
    Establish();
    EXPECT_EQ(Tx(), "120000010603007FBEBB140204E5AFA9BC030101");
    EXPECT_EQ(Rx("120000010603007FBEBB140204E5AFA9BC030101"), TPP_LINK_OK);
    EXPECT_EQ(Tx(), "200000");
    EXPECT_EQ(Rx("200000"), TPP_LINK_OK);
    EXPECT_EQ(State(), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  }
  /// The HELLO of the peer.
  Bytes PeerHello(bool echo) const {
    Bytes b = Hex(echo ? "0111D4C3B2A144332211" : "0011D4C3B2A144332211");
    b[0] = echo ? 0x01 : 0x00;
    const Bytes t = {0xF4,
                     0x00,
                     static_cast<std::uint8_t>(rc_.peer_max_message),
                     static_cast<std::uint8_t>(rc_.peer_max_message >> 8),
                     rc_.peer_frag_window,
                     rc_.peer_caps,
                     static_cast<std::uint8_t>(rc_.peer_names),
                     static_cast<std::uint8_t>(rc_.peer_names >> 8)};
    b.insert(b.end(), t.begin(), t.end());
    return b;
  }
  /// A ping through the public entry point.
  std::int32_t Ping() {
    return tpp_link_ping(l(), this, &Rig::OnResult, now);
  }
  // An application publish through the public entry point (it needs a message layer; the channel tests link a fake one).
  /// An application publish through the public entry point (it needs a message layer).
  std::int32_t Publish(std::uint32_t channel, std::uint32_t id, const Bytes& payload, bool ack) {
    tpp_link_publish_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = payload.data();
    a.payload_len = static_cast<std::uint32_t>(payload.size());
    a.user = this;
    a.on_result = &Rig::OnResult;
    a.channel = channel;
    a.id = id;
    a.flags = ack ? TPP_LINK_PUB_ACK : 0U;
    return tpp_link_publish(l(), &a, now);
  }
  /// A local close.
  std::int32_t Close(std::uint32_t reason) {
    return tpp_link_close(l(), reason, now);
  }
  /// Records a result.
  static void OnResult(void* u, const tpp_link_result* r) {
    static_cast<Rig*>(u)->results.push_back({r->call_id, r->status});
  }

  /// The clock in milliseconds.
  std::uint64_t now = 1000;
  /// The events, in order.
  std::vector<Seen> seen;
  /// The results, in order.
  std::vector<Result> results;

 private:
  /// The nonce source: always 0.
  static std::uint32_t Nonce(void*) {
    return 0;
  }
  /// Records an event.
  static void OnEvent(void* u, const tpp_link_event* e) {
    static_cast<Rig*>(u)->seen.push_back({e->code, e->arg});
  }

  /// The settings.
  RigConfig rc_;
  /// The configuration.
  tpp_link_config cfg_ = {};
  /// The caller memory of the link.
  std::vector<std::uint64_t> mem_;
  /// The link.
  tpp_link* link_ = nullptr;
  /// The result of tpp_link_init.
  std::int32_t rc_rc_ = 0;
};

}  // namespace tpp_test

#endif  // TPP_TESTS_SETUP_RIG_H_
