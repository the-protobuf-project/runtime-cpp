// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/side.cc side.cc: one link of the pair with its application,
 * its key table and its crypto (Side in pair.h). @ingroup link_tests */
#include "pair.h"

namespace tpp_sec {
namespace {

/// The transport facts of both sides: whole units, integrity, ordered, reliable.
constexpr uint32_t kFlags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY |
                            TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;

}  // namespace

/// Makes the link from its configuration, and enables security with key 1 when secure;
/// link is null when either fails.
Side::Side(uint32_t nonce, uint32_t mtu, bool secure, const Key& k)
    : key(k), nonce_(nonce), secure_(secure) {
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
int32_t Side::on_message(void* u, const tpp_link_message* m) {
  static_cast<Side*>(u)->messages.emplace_back(m->payload, m->payload + m->payload_len);
  return TPP_LINK_OK;
}

/// Keeps the code and arg of an event in events.
void Side::on_event(void* u, const tpp_link_event* e) {
  static_cast<Side*>(u)->events.push_back({e->code, e->arg});
}

/// Copies key into k when id is 1 and the side has a key; TPP_LINK_E_NOT_FOUND otherwise.
int32_t Side::key_for(void* u, uint32_t id, uint8_t k[32]) {
  if (id != 1 || !static_cast<Side*>(u)->has_key) {
    return TPP_LINK_E_NOT_FOUND;
  }
  std::memcpy(k, static_cast<Side*>(u)->key.data(), 32);
  return TPP_LINK_OK;
}

/// Counts the events with this code and arg (arg -1: any).
int Side::count(uint32_t code, int32_t arg) const {
  int n = 0;
  for (const Event& e : events) {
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

/// Publishes payload on channel 1, id 32 (acknowledged when ack is not 0); the result of
/// tpp_link_publish.
int32_t Side::publish(const Unit& payload, uint32_t ack, uint64_t now) {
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

}  // namespace tpp_sec
