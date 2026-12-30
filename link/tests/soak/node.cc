// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/node.cc One end of the soak; see node.h. @ingroup link_tests */
#include "link/tests/soak/node.h"

#include <cstring>

namespace tpp_soak {
namespace {
/// Slots of the bad link (units stored while delayed or held).
constexpr std::uint32_t kBadSlots = 256;
}  // namespace

/// Builds the link and the bad link of one side; check ok().
Node::Node(const NodeSetup& s, Ledger& ledger) : s_(s), ledger_(ledger) {
  cfg_.struct_size = sizeof(cfg_);
  cfg_.abi_version = TPP_LINK_ABI_VERSION;
  cfg_.codecs = &codec_;
  cfg_.codecs_len = 1;
  cfg_.transport_flags = s.inner.flags;
  cfg_.mtu = s.inner.mtu;
  cfg_.max_packet = s.inner.mtu - 4U;  // the CRC trailer takes 4 bytes of the unit
  cfg_.channels = kChannels + 1U;
  cfg_.max_message = kMaxMessage;
  cfg_.rx_slots =
      2;  // fewer than the concurrent fragmented messages, so that BUSY happens
  cfg_.tx_slots = 3;
  cfg_.max_calls = 4;
  cfg_.names_count = kNames;
  cfg_.names_digest = 0x50A4C0DEU;
  cfg_.schema_digest = 0x5EEDU;
  cfg_.user = this;
  cfg_.nonce = &Node::Nonce;
  cfg_.on_message = &Node::OnMessage;
  cfg_.on_request = &Node::OnRequest;
  cfg_.on_event = &Node::OnEvent;
  const std::uint32_t size = tpp_link_state_size(&cfg_);
  if (size == 0U) {
    return;
  }
  mem_.assign(size / 8U + 2U, 0U);
  if (tpp_link_init(mem_.data(), size, &cfg_, &link_) != TPP_LINK_OK) {
    return;
  }

  slots_.assign(kBadSlots, tpp_host_bad_slot{});
  data_.assign(static_cast<std::size_t>(kBadSlots) * s.inner.mtu, 0U);
  tpp_host_bad_config bc = {};
  bc.inner = s.inner;
  bc.direction = TPP_HOST_BAD_SEND;
  bc.seed = Mix(s.seed * 2U + s.index + 1U);
  bc.rates = s.profile->rates;
  bc.delay_min_ms = s.profile->delay_min_ms;
  bc.delay_max_ms = s.profile->delay_max_ms;
  bc.reorder_hold_ms = s.profile->hold_ms;
  bc.slots = slots_.data();
  bc.slot_count = kBadSlots;
  bc.data = data_.data();
  bc.data_len = static_cast<std::uint32_t>(data_.size());
  bc.unit_max = s.inner.mtu;
  if (tpp_host_bad_init(&bad_, &bc) != TPP_LINK_OK ||
      tpp_host_bad_ops(&bad_, &ops_) != TPP_LINK_OK) {
    return;
  }

  tx_.assign(tpp_link_wire_unit_size(&cfg_) + 8U, 0U);
  rx_.assign(s.inner.mtu + 8U, 0U);
  tpp_host_pump_config pc = {};
  pc.link = link_;
  pc.ops = &ops_;
  pc.tx_buf = tx_.data();
  pc.tx_cap = static_cast<std::uint32_t>(tx_.size());
  pc.rx_buf = rx_.data();
  pc.rx_cap = static_cast<std::uint32_t>(rx_.size());
  ok_ = tpp_host_pump_init(&pump_, &pc) == TPP_LINK_OK;
}

/// Starts the handshake.
void Node::Start(std::uint64_t now) {
  now_ = now;
  (void)tpp_link_transport_up(link_, Nonce(this), now);
}

/// One step at now: the bad link releases due units, pending replies are offered, the
/// pump moves bytes.
void Node::Step(std::uint64_t now) {
  now_ = now;
  (void)tpp_host_bad_advance(&bad_, now);
  // tpp_link_reply may run callbacks when called outside one (a deferred session loss is
  // acted on at any entry point), and EV_LOST clears the queue: work on a snapshot, and
  // drop it when the session changed.
  std::deque<PendingReply> todo;
  todo.swap(replies_);
  while (!todo.empty()) {
    const PendingReply r = todo.front();
    todo.pop_front();
    const std::uint32_t before = session_;
    const bool done = TryReply(r);
    if (session_ != before) {
      break;  // the call ids of the old session are void
    }
    if (!done) {
      replies_.push_back(r);
    }
  }
  if (tpp_host_pump_step(&pump_, now) != TPP_LINK_OK) {
    ++step_errors;
  }
}

/// The earliest deadline of the link and the bad link; UINT64_MAX when neither has one.
std::uint64_t Node::NextDeadline() const {
  const std::uint64_t a = tpp_link_next_deadline(link_),
                      b = tpp_host_bad_next_deadline(&bad_);
  return a < b ? a : b;
}

/// A number that changes whenever anything moved here: units sent and received, and
/// callbacks.
std::uint64_t Node::Activity() const {
  tpp_host_pump_stats st;
  tpp_host_pump_stats_get(&pump_, &st);
  return st.rx_units + st.tx_units + events_;
}

/// The link's counters.
tpp_link_counters Node::Counters() const {
  tpp_link_counters c = {};
  c.struct_size = sizeof(c);
  c.abi_version = TPP_LINK_ABI_VERSION;
  (void)tpp_link_get_counters(link_, &c);
  return c;
}

/// What the bad link did.
tpp_host_bad_counters Node::BadStats() const {
  tpp_host_bad_counters c;
  tpp_host_bad_stats(&bad_, &c);
  return c;
}

/// Offers the reply of a call; true when it is done with (accepted, or no longer
/// possible).
bool Node::TryReply(const PendingReply& r) {
  const std::uint32_t n = ReplyLen(s_.seed, r.key, r.counter);
  std::uint8_t buf[kMaxMessage];
  FillPayload(s_.seed, ReplyKey(r.key), r.counter, n, buf);
  const std::int32_t rc = tpp_link_reply(link_, r.call_id, 0, buf, n, now_);
  if (rc == TPP_LINK_OK) {
    ++events_;
  }
  return rc != TPP_LINK_E_WOULD_BLOCK;  // any other refusal: the call is gone (expired,
                                        // session lost); drop the reply
}

/// Records a delivered publish in the ledger.
std::int32_t Node::OnMessage(void* u, const tpp_link_message* m) {
  Node* n = static_cast<Node*>(u);
  ++n->events_;
  n->ledger_.OnDelivery(1U - n->s_.index, m->channel,
                        m->acknowledged != 0U ? Kind::kAck : Kind::kBe, m->id, m->payload,
                        m->payload_len, n->session_);
  return TPP_LINK_OK;
}

/// Records a delivered request in the ledger and replies to it, now or later.
std::int32_t Node::OnRequest(void* u, const tpp_link_request* r) {
  Node* n = static_cast<Node*>(u);
  ++n->events_;
  const std::int64_t c =
      n->ledger_.OnDelivery(1U - n->s_.index, r->channel, Kind::kCall, r->id, r->payload,
                            r->payload_len, n->session_);
  if (c >= 0) {
    const PendingReply p{r->call_id, Key(1U - n->s_.index, r->channel, false),
                         static_cast<std::uint32_t>(c)};
    if (!n->TryReply(p)) {
      n->replies_.push_back(p);
    }
  }
  return TPP_LINK_OK;
}

/// Counts the opens and losses; a loss starts a new session and drops the replies of the
/// old one.
void Node::OnEvent(void* u, const tpp_link_event* e) {
  Node* n = static_cast<Node*>(u);
  ++n->events_;
  if (e->code == TPP_LINK_EV_OPEN) {
    ++n->opened;
  }
  if (e->code == TPP_LINK_EV_LOST) {
    ++n->session_;
    n->replies_.clear();  // the call ids belong to the old session
    if (e->arg >= 1 && e->arg <= 5) {
      ++n->lost[e->arg];
    }
  }
}

/// A fresh non-zero nonce, from the seed, the side and a count.
std::uint32_t Node::Nonce(void* u) {
  Node* n = static_cast<Node*>(u);
  const std::uint32_t v = static_cast<std::uint32_t>(
      Mix(n->s_.seed ^ (static_cast<std::uint64_t>(n->s_.index) << 40) ^ ++n->nonces_));
  return v == 0U ? 1U : v;
}

/// Gives the result of a sent message to the ledger.
void Node::OnResult(void* u, const tpp_link_result* r) {
  const Ref* ref = static_cast<Ref*>(u);
  ++ref->node->events_;
  ref->node->ledger_.OnResult(ref->key, ref->counter,
                              static_cast<std::int32_t>(r->status), r->payload,
                              r->payload_len);
}

}  // namespace tpp_soak
