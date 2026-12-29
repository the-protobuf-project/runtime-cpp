// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/interop/peer/peer_link.cc The link of a peer: build, session control and the callbacks; see peer_link.h. @ingroup link_tests */
#include "link/tests/interop/peer/peer_link.h"

#include "link/tests/interop/peer/lp.h"
#include "link/tests/soak/rng.h"

namespace tpp_interop {
namespace {
/// Names of the event codes 1..14 as the peer reports them (13 and 14 only from a protected link, the README of this folder, "Protected peers").
const char* const kEventNames[] = {"",          "OPEN",   "LOST",     "CAN_SEND",       "NAMES_DIFFER",   "SCHEMAS_DIFFER", "INCOMPATIBLE",
                                    "NO_CODEC",  "NOT_OPEN", "CALL_CANCELLED", "CALL_EXPIRED", "REQUEST_END", "STREAM_FAILED", "SECURITY_REFUSED", "SECURITY_DIFFERS"};
/// Digests both sides share (the name table and the schemas are the same on both).
constexpr std::uint32_t kNamesDigest = 0x50A4C0DEU, kSchemaDigest = 0x5EEDU;
}  // namespace

LinkSetup SetupOf(const std::vector<std::uint64_t>& n) {
  const auto u = [&n](std::size_t i) { return static_cast<std::uint32_t>(n[i]); };
  LinkSetup s;
  s.role = u(0);
  s.unit = u(1), s.flags = u(2), s.channels = u(3), s.max_message = u(4), s.rx_slots = u(5), s.tx_slots = u(6), s.max_calls = u(7), s.ids = u(8);
  s.seed = n[9];
  s.stream_window = n.size() > 10U ? u(10) : 0U;
  return s;
}

std::string CountersLine(const tpp_link_counters& k) {
  std::string out = "counters";
  for (const std::uint32_t v : {k.packets_in, k.packets_out, k.retransmits, k.sessions_opened, k.sessions_lost, k.would_block, k.calls_expired, k.handler_bad_result, k.refused_busy, k.drop_no_slot}) out += " " + std::to_string(v);
  return out;
}

PeerLink::~PeerLink() { Release(); }

void PeerLink::Release() {
  if (link_ != nullptr) {
    if (factory_.release) factory_.release();
    else (void)tpp_link_deinit(link_);
  }
  link_ = nullptr;
}

void PeerLink::Fill(const LinkSetup& s, tpp_link_config* cfg) {
  *cfg = {};
  cfg->struct_size = sizeof(*cfg);
  cfg->abi_version = TPP_LINK_ABI_VERSION;
  cfg->codecs = &codec_;
  cfg->codecs_len = 1;
  cfg->transport_flags = s.flags;
  cfg->mtu = s.unit;
  const bool trailer = (s.flags & (TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED)) != (TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED);  // spec.md 4.2
  cfg->max_packet = trailer ? (s.unit >= 4U ? s.unit - 4U : 0U) : s.unit;  // the CRC trailer takes 4 bytes of the unit
  cfg->channels = s.channels;
  cfg->max_message = s.max_message;
  cfg->rx_slots = s.rx_slots;
  cfg->tx_slots = s.tx_slots;
  cfg->max_calls = s.max_calls;
  cfg->names_count = s.ids;
  cfg->names_digest = kNamesDigest;
  cfg->schema_digest = kSchemaDigest;
  cfg->user = this;
  cfg->nonce = &PeerLink::Nonce;
  cfg->on_message = &PeerLink::OnMessage;
  cfg->on_request = &PeerLink::OnRequest;
  cfg->on_event = &PeerLink::OnEvent;
  cfg->stream_window = s.stream_window;
  if (s.stream_window != 0U) {
    cfg->on_item = &PeerLink::OnItem;
    cfg->on_ritem = &PeerLink::OnRitem;
  }
}

std::int32_t PeerLink::Probe(const LinkSetup& s) {
  tpp_link_config cfg;
  Fill(s, &cfg);
  const std::uint32_t size = tpp_link_state_size(&cfg);
  if (size == 0U || (s.flags & TPP_LINK_T_BOUNDARIES) == 0U) return TPP_LINK_E_INVALID_ARGUMENT;  // datagram bindings only
  std::vector<std::uint64_t> mem(size / 8U + 2U, 0U);
  tpp_link* trial = nullptr;
  const std::int32_t rc = tpp_link_init(mem.data(), size, &cfg, &trial);
  if (rc == TPP_LINK_OK) (void)tpp_link_deinit(trial);
  return rc;
}

std::int32_t PeerLink::Init(const LinkSetup& s) {
  const std::int32_t rc = Probe(s);
  if (rc != TPP_LINK_OK) return rc;  // refused: the old link, the nonce count and the open results stay as they were
  setup_ = s;
  nonces_ = 0;
  return Build();
}

std::int32_t PeerLink::Build() {
  Release();
  refs_.clear();
  Fill(setup_, &cfg_);
  const std::uint32_t size = tpp_link_state_size(&cfg_);
  if (size == 0U) return TPP_LINK_E_INVALID_ARGUMENT;
  mem_.assign(size / 8U + 2U, 0U);
  const std::uint32_t wire = tpp_link_wire_unit_size(&cfg_);
  tx_.assign(wire > 2048U ? wire : 2048U, 0U);
  std::int32_t rc = factory_.make ? factory_.make(cfg_, &link_) : tpp_link_init(mem_.data(), size, &cfg_, &link_);
  if (rc == TPP_LINK_OK && security.on) rc = EnableSecurity(link_, security, cfg_.max_packet, &sec_scratch_);
  if (rc != TPP_LINK_OK && link_ != nullptr) Release();  // a link that was asked to be protected and is not never runs
  return rc;
}

std::int32_t PeerLink::Up(std::uint64_t now) { return tpp_link_transport_up(link_, Nonce(this), now); }

std::int32_t PeerLink::Down(std::uint64_t now) { return tpp_link_transport_down(link_, now); }

std::int32_t PeerLink::Restart(std::uint64_t now) {
  (void)tpp_link_transport_down(link_, now);  // a rebooted device lost everything: the open results end UNAVAILABLE
  const std::int32_t rc = Build();
  return rc != TPP_LINK_OK ? rc : Up(now);
}

std::int32_t PeerLink::Close(std::uint64_t now) { return tpp_link_close(link_, 0, now); }

std::int32_t PeerLink::SetMtu(std::uint64_t now, std::uint32_t mtu) { return tpp_link_set_mtu(link_, mtu, now); }

std::int32_t PeerLink::Counters(tpp_link_counters* c) const {
  *c = {};
  c->struct_size = sizeof(*c);
  c->abi_version = TPP_LINK_ABI_VERSION;
  return tpp_link_get_counters(link_, c);
}

void PeerLink::Out(const std::string& line) {
  const bool delivery = line.compare(0, 8, "message ") == 0 || line.compare(0, 8, "request ") == 0 || line.compare(0, 5, "item ") == 0 || line.compare(0, 6, "ritem ") == 0;
  if (fault == Fault::kDropDone && line.compare(0, 5, "done ") == 0 && ++dones_ == 1U) return;
  emit_(ctx_, line);
  if (fault == Fault::kDupDelivery && delivery && ++deliveries_ == 3U) emit_(ctx_, line);
}

std::int32_t PeerLink::OnMessage(void* u, const tpp_link_message* m) {
  PeerLink* p = static_cast<PeerLink*>(u);
  p->Out("message " + std::to_string(m->channel) + " " + std::to_string(m->id) + " " + (m->acknowledged != 0U ? "1" : "0") + " " + ToHex(m->payload, m->payload_len));
  return TPP_LINK_OK;
}

std::int32_t PeerLink::OnRequest(void* u, const tpp_link_request* r) {
  PeerLink* p = static_cast<PeerLink*>(u);
  p->Out("request " + std::to_string(r->call_id) + " " + std::to_string(r->channel) + " " + std::to_string(r->id) + " " + std::to_string(r->deadline_ms) + " " +
         ToHex(r->payload, r->payload_len));
  if (p->on_request != nullptr) p->on_request(p->ctx_, r);
  return TPP_LINK_OK;
}

void PeerLink::OnEvent(void* u, const tpp_link_event* e) {
  PeerLink* p = static_cast<PeerLink*>(u);
  if (e->code == TPP_LINK_EV_LOST) ++p->lost;
  const std::string name = e->code >= 1U && e->code <= 14U ? kEventNames[e->code] : "EV" + std::to_string(e->code);
  p->Out("event " + name + " " + std::to_string(e->arg) + (e->code == TPP_LINK_EV_STREAM_FAILED ? " " + std::to_string(e->arg2) : ""));
}

std::uint32_t PeerLink::Nonce(void* u) {
  PeerLink* p = static_cast<PeerLink*>(u);
  const std::uint32_t v = static_cast<std::uint32_t>(tpp_soak::Mix(p->setup_.seed ^ (static_cast<std::uint64_t>(p->setup_.role) << 40U) ^ ++p->nonces_));
  return v == 0U ? 1U : v;
}

void PeerLink::OnResult(void* u, const tpp_link_result* r) {
  const Ref ref = *static_cast<Ref*>(u);
  ref.self->refs_.erase(ref.tag);
  const std::string head = std::to_string(ref.tag) + " " + std::to_string(r->status);
  if (ref.call) ref.self->Out("result " + head + " " + ToHex(r->payload, r->payload_len));
  else ref.self->Out("done " + head);
}

}  // namespace tpp_interop
