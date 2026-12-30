// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/security/pair.cc pair.cc: two links of the core on a wire that a test can read and change (pair.h). @ingroup link_tests */
#include "pair.h"

namespace tpp_sec {
namespace {

constexpr uint32_t kFlags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;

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
Key alice() { return {0x77, 0x07, 0x6d, 0x0a, 0x73, 0x18, 0xa5, 0x7d, 0x3c, 0x16, 0xc1, 0x72, 0x51, 0xb2, 0x66, 0x45, 0xdf, 0x4c, 0x2f, 0x87, 0xeb, 0xc0, 0x99, 0x2a, 0xb1, 0x77, 0xfb, 0xa5, 0x1d, 0xb9, 0x2c, 0x2a}; }
/// The ephemeral private key of Bob in RFC 7748 section 6.1.
Key bob() { return {0x5d, 0xab, 0x08, 0x7e, 0x62, 0x4a, 0x8a, 0x4b, 0x79, 0xe1, 0x7f, 0x8b, 0x83, 0x80, 0x0e, 0xe6, 0x6f, 0x3b, 0xb1, 0x29, 0x26, 0x18, 0xb6, 0xfd, 0x1c, 0x2f, 0x8b, 0x27, 0xff, 0x88, 0xe0, 0xeb}; }
/// Makes the link from its configuration, and enables security with key 1 when secure; link is null when either fails.
Side::Side(uint32_t nonce, uint32_t mtu, bool secure, const Key &k) : key(k), nonce_(nonce), secure_(secure) {
    digests_ = {0u, 0x01020304u};
    cfg_.struct_size = sizeof cfg_;
    cfg_.abi_version = TPP_LINK_ABI_VERSION;
    cfg_.names_prefix_digests = digests_.data();
    cfg_.codecs = codecs_.data();
    cfg_.codecs_len = 1;
    cfg_.user = this;
    cfg_.on_message = &Side::on_message;
    cfg_.on_request = &Side::on_request;
    cfg_.on_event = &Side::on_event;
    cfg_.on_item = &Side::on_item;
    cfg_.on_ritem = &Side::on_item;
    cfg_.nonce = &Side::next_nonce;
    cfg_.transport_flags = kFlags;
    cfg_.max_packet = 244;
    cfg_.mtu = mtu;
    cfg_.channels = 4;
    cfg_.max_message = 1024;
    cfg_.rx_slots = 2;
    cfg_.tx_slots = 2;
    cfg_.max_calls = 4;
    cfg_.frag_window = 8;
    cfg_.reassembly_timeout_ms = 3000;
    cfg_.setup_timeout_ms = 10000;
    cfg_.names_count = 1;
    cfg_.names_digest = 0x01020304u;
    cfg_.schema_digest = 0x0A0B0C0Du;
    const uint32_t bytes = tpp_link_state_size(&cfg_);
    block_.assign(bytes / 8u + 1u, 0u);
    scratch_.assign(2048, 0);
    if (tpp_link_init(block_.data(), bytes, &cfg_, &link) != TPP_LINK_OK) {
        link = nullptr;
        return;
    }
    if (secure_) {
        tpp_link_security s = {};
        s.struct_size = sizeof s;
        s.abi_version = TPP_LINK_SECURITY_ABI_VERSION;
        s.crypto = crypto.crypto();
        s.user = this;
        s.key_for = &Side::key_for;
        s.scratch = scratch_.data();
        s.scratch_len = static_cast<uint32_t>(scratch_.size());
        s.key_id = 1;
        if (tpp_link_security_enable(link, &s) != TPP_LINK_OK) {
            link = nullptr;
        }
    }
}

/// Keeps the payload of a received message in messages.
int32_t Side::on_message(void *u, const tpp_link_message *m) {
    static_cast<Side *>(u)->messages.emplace_back(m->payload, m->payload + m->payload_len);
    return TPP_LINK_OK;
}

/// Keeps the code and arg of an event in events.
void Side::on_event(void *u, const tpp_link_event *e) {
    static_cast<Side *>(u)->events.push_back({e->code, e->arg});
}

/// Copies key into k when id is 1 and the side has a key; TPP_LINK_E_NOT_FOUND otherwise.
int32_t Side::key_for(void *u, uint32_t id, uint8_t k[32]) {
    if (id != 1 || !static_cast<Side *>(u)->has_key) {
        return TPP_LINK_E_NOT_FOUND;
    }
    std::memcpy(k, static_cast<Side *>(u)->key.data(), 32);
    return TPP_LINK_OK;
}

/// Counts the events with this code and arg (arg -1: any).
int Side::count(uint32_t code, int32_t arg) const {
    int n = 0;
    for (const Event &e : events) {
        n += (e.code == code && (arg == -1 || e.arg == arg)) ? 1 : 0;
    }
    return n;
}

/// The security counters of the link (zero when it has none).
tpp_link_security_counters Side::counters() const {
    tpp_link_security_counters c = {};
    c.struct_size = sizeof c;
    c.abi_version = TPP_LINK_SECURITY_ABI_VERSION;
    (void)tpp_link_get_security_counters(link, &c);
    return c;
}

/// Publishes payload on channel 1, id 32 (acknowledged when ack is not 0); the result of tpp_link_publish.
int32_t Side::publish(const Unit &payload, uint32_t ack, uint64_t now) {
    tpp_link_publish_args a = {};
    a.struct_size = sizeof a;
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = payload.data();
    a.payload_len = static_cast<uint32_t>(payload.size());
    a.channel = 1;
    a.id = 32;
    a.flags = ack != 0 ? TPP_LINK_PUB_ACK : 0u;
    return tpp_link_publish(link, &a, now);
}

/// Two sides with the same key and nonces such that B is the initiator; the crypto of A gets Bob's ephemeral key and that of B Alice's.
Pair::Pair(bool a_secure, bool b_secure, uint32_t mtu_a, uint32_t mtu_b)
    : a(0x11223344u, mtu_a, a_secure, seq(0, 1)), b(0xA1B2C3D4u, mtu_b, b_secure, seq(0, 1)) {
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
            for (int i = 0; i < 1000 && tpp_link_poll_send(s[from]->link, buf, sizeof buf, &n, now) == TPP_LINK_OK && n > 0; i++) {
                Unit u(buf, buf + n);
                log.emplace_back(from, u);
                moved = true;
                if (!hook || hook(from, u)) {
                    (void)tpp_link_receive(s[1 - from]->link, u.data(), static_cast<uint32_t>(u.size()), now);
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
    return tpp_link_get_state(a.link) == TPP_LINK_STATE_OPEN && tpp_link_get_state(b.link) == TPP_LINK_STATE_OPEN;
}

/// Counts the plain units that side from sent and a required side may not send plain: DATA other than SECURE, and an ACK of a channel above 0.
int Pair::leaks(int from) const {
    int n = 0;
    for (const auto &e : log) {
        const Unit &u = e.second;
        const unsigned type = (u[0] >> 4) & 3u;
        n += (e.first == from && !is_sealed(u) && ((type == 1 && !is_secure(u)) || (type == 2 && (u[1] >> 4) != 0))) ? 1 : 0;
    }
    return n;
}
/// The index-th unit that side from sent (before the hook); empty when there is none.
Unit Pair::sent(int from, size_t index) const {
    for (const auto &e : log) {
        if (e.first == from && index-- == 0) {
            return e.second;
        }
    }
    return {};
}

}  // namespace tpp_sec
