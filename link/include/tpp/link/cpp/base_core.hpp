/**
 * @file base_core.hpp
 * The members of LinkBase that are not templates: start, the entry points, the handler table and the C callbacks (api.md section 5.1).
 */
#ifndef TPP_LINK_CPP_BASE_CORE_HPP_
#define TPP_LINK_CPP_BASE_CORE_HPP_

#include "tpp/link/cpp/base.hpp"

namespace tpp::link {

/** The header (struct_size, abi_version) of a C struct of the caller. */
template <class S>
inline S c_head() {
  S s{};
  s.struct_size = static_cast<std::uint32_t>(sizeof(S));
  s.abi_version = TPP_LINK_ABI_VERSION;
  return s;
}

/** The definition of LinkBase::start (documented in base.hpp). */
inline void LinkBase::start(const Limits& l, const Config& cfg, const Facts& f, const Buffers& b) {
  b_ = b;
  max_mtu_ = l.mtu;
  nonce_ = cfg.nonce;
  init_ = Status::InvalidArgument;
  if (!l.valid() || f.mtu > l.mtu || cfg.codecs.len < 1 || cfg.codecs.len > 8) return;
  std::uint8_t ids[8]{};
  for (std::uint32_t i = 0; i < cfg.codecs.len; ++i) ids[i] = static_cast<std::uint8_t>(cfg.codecs.ids[i]);
  tpp_link_config c = c_head<tpp_link_config>();
  c.names_prefix_digests = cfg.names.prefix_digests;
  c.codecs = ids;
  c.codecs_len = cfg.codecs.len;
  c.user = this;
  c.on_message = &LinkBase::on_message_c;
  c.on_request = &LinkBase::on_request_c;
  c.on_event = &LinkBase::on_event_c;
  c.nonce = cfg.nonce != nullptr ? &LinkBase::nonce_c : nullptr;
  c.transport_flags = f.flags();
  c.max_packet = l.max_packet;
  c.mtu = f.mtu;
  c.channels = l.channels;
  c.max_message = l.max_message;
  c.rx_slots = l.rx_slots;
  c.tx_slots = l.tx_slots;
  c.max_calls = l.max_calls;
  c.frag_window = cfg.timers.frag_window;
  c.ack_timeout_ms = cfg.timers.ack_timeout_ms;
  c.retries = cfg.timers.retries;
  c.reassembly_timeout_ms = cfg.timers.reassembly_timeout_ms;
  c.setup_timeout_ms = cfg.timers.setup_timeout_ms;
  c.stream_window = l.window();
  c.on_item = &LinkBase::on_item_c;
  c.on_ritem = &LinkBase::on_ritem_c;
  streams_.bind(b.streams, b.streams_n);
  c.names_count = cfg.names.count;
  c.names_digest = cfg.names.digest;
  c.schema_digest = cfg.schema_digest;
  const std::uint32_t need = tpp_link_state_size(&c);
  if (need == 0) return;
  if (need > b.state_n || tpp_link_wire_unit_size(&c) > b.tx_n || b.scratch_n == 0) {
    init_ = Status::BufferTooSmall;
    return;
  }
  init_ = Status::from_c(tpp_link_init(b.state, b.state_n, &c, &c_));
}

/** The definition of LinkBase::stop (documented in base.hpp). */
inline void LinkBase::stop() {
  if (c_ != nullptr) (void)tpp_link_deinit(c_);
  c_ = nullptr;
}

/** The definition of LinkBase::up (documented in base.hpp). */
inline Status LinkBase::up(std::uint32_t nonce, std::uint64_t now) {
  now_ = now;
  return Status::from_c(tpp_link_transport_up(c_, nonce, now));
}

/** The definition of LinkBase::down (documented in base.hpp). */
inline Status LinkBase::down(std::uint64_t now) {
  now_ = now;
  const Status s = Status::from_c(tpp_link_transport_down(c_, now));
  if (s.ok()) end_served(Rpc::Unavailable);  // Ev::Lost has told the calls of a session that existed: this is for the rest
  return s;
}

/** The definition of LinkBase::close (documented in base.hpp). */
inline Status LinkBase::close(std::uint32_t reason, std::uint64_t now) {
  now_ = now;
  const Status s = Status::from_c(tpp_link_close(c_, reason, now));
  if (s.ok()) end_served(Rpc::Unavailable);  // a local close raises no Ev::Lost
  return s;
}

/** The definition of LinkBase::mtu_changed (documented in base.hpp). */
inline Status LinkBase::mtu_changed(std::uint32_t mtu, std::uint64_t now) {
  now_ = now;
  if (mtu > max_mtu_) {  // like the C core, enter first (the due timers run, BAD_STATE inside a callback), then refuse the size
    const Status s = Status::from_c(tpp_link_tick(c_, now));
    return s.ok() ? Status(Status::InvalidArgument) : s;
  }
  return Status::from_c(tpp_link_set_mtu(c_, mtu, now));
}

/** The definition of LinkBase::receive (documented in base.hpp). */
inline Status LinkBase::receive(std::span<const std::byte> bytes, std::uint64_t now) {
  now_ = now;
  const Status s = Status::from_c(tpp_link_receive(c_, reinterpret_cast<const std::uint8_t*>(bytes.data()),
                                                   static_cast<std::uint32_t>(bytes.size()), now));
  flush_consumes(now);  // the items that handlers took while the core counted them
  return s;
}

/** The definition of LinkBase::tick (documented in base.hpp). */
inline Status LinkBase::tick(std::uint64_t now) {
  now_ = now;
  return Status::from_c(tpp_link_tick(c_, now));
}

/** The definition of LinkBase::poll_send (documented in base.hpp). */
inline Result<std::size_t> LinkBase::poll_send(std::span<std::byte> out, std::uint64_t now) {
  std::uint32_t n = 0;
  now_ = now;
  const std::int32_t rc =
      tpp_link_poll_send(c_, reinterpret_cast<std::uint8_t*>(out.data()), static_cast<std::uint32_t>(out.size()), &n, now);
  if (rc != TPP_LINK_OK) return Status::from_c(rc);
  return static_cast<std::size_t>(n);
}

/** The definition of LinkBase::peer_info (documented in base.hpp). */
inline Status LinkBase::peer_info(tpp_link_peer_info& out) const {
  out = c_head<tpp_link_peer_info>();
  return Status::from_c(tpp_link_get_peer_info(c_, &out));
}

/** The definition of LinkBase::counters (documented in base.hpp). */
inline Status LinkBase::counters(tpp_link_counters& out) const {
  out = c_head<tpp_link_counters>();
  return Status::from_c(tpp_link_get_counters(c_, &out));
}

/** The definition of LinkBase::find (documented in base.hpp). */
inline Entry* LinkBase::find(std::uint32_t id) {
  for (std::uint32_t i = 0; i < b_.table_n; ++i) {
    if (b_.table[i].kind != Kind::Free && b_.table[i].id == id) return &b_.table[i];
  }
  return nullptr;
}

/** The definition of LinkBase::claim (documented in base.hpp). */
inline Status LinkBase::claim(std::uint32_t id, Kind kind, Entry*& out) {
  if (id < TPP_LINK_FIRST_ID || id > 16383) return Status::InvalidArgument;
  Entry* e = find(id);
  if (e != nullptr && e->kind == Kind::Retired) return Status::UnknownId;
  for (std::uint32_t i = 0; e == nullptr && i < b_.table_n; ++i) {
    if (b_.table[i].kind == Kind::Free) e = &b_.table[i];
  }
  if (e == nullptr) return Status::BufferTooSmall;
  e->id = id;
  e->kind = kind;
  out = e;
  return Status::Ok;
}

/** The definition of LinkBase::retire (documented in base.hpp). */
inline Status LinkBase::retire(std::uint32_t id) {
  Entry* e = nullptr;
  Status s = claim(id, Kind::Retired, e);
  if (s.ok()) e->fn = nullptr;
  return s.value() == Status::UnknownId ? Status(Status::Ok) : s;
}

/** The definition of LinkBase::take_pending (documented in base.hpp). */
inline Pending* LinkBase::take_pending() {
  for (std::uint32_t i = 0; i < b_.pend_n; ++i) {
    if (!b_.pend[i].used) {
      b_.pend[i] = Pending{};
      b_.pend[i].used = true;
      b_.pend[i].owner = this;
      return &b_.pend[i];
    }
  }
  return nullptr;
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_CORE_HPP_
