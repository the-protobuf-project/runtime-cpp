// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/base_core.hpp
 * The members of LinkBase that are not templates: start, the entry points, the handler
 * table and the C callbacks (api.md section 5.1).
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_CORE_HPP_
#define TPP_LINK_CPP_BASE_CORE_HPP_

#include "tpp/link/cpp/base.hpp"
#include "tpp/link/cpp/sizes.hpp"

namespace tpp::link {

/** The header (struct_size, abi_version) of a C struct of the caller. @return the header
 * (struct_size, abi_version) of a C struct of the caller */
template <class S> inline S c_head() {
  S s{};
  s.struct_size = static_cast<std::uint32_t>(sizeof(S));
  s.abi_version = TPP_LINK_ABI_VERSION;
  return s;
}

/** The definition of LinkBase::start (documented in base.hpp). */
inline void LinkBase::start(const Limits& l, const Config& cfg, const Facts& f,
                            const Buffers& b) {
  b_ = b;
  max_mtu_ = l.mtu;
  nonce_ = cfg.nonce;
  names_count_ = cfg.names.count, names_digest_ = cfg.names.digest,
  schema_digest_ = cfg.schema_digest;
  init_ = Status::InvalidArgument;
  if (!l.valid() || f.mtu > l.mtu || cfg.codecs.len < 1 || cfg.codecs.len > 8) {
    return;
  }
  const bool protect = cfg.security.crypto != nullptr;
  if (protect && TPP_LINK_SECURITY == 0) {  // asked for protection that this build cannot
                                            // give: never a plain link instead
    init_ = Status::Unsupported;
    return;
  }
  if (protect != l.secure) {
    return;  // a Config that asks for protection needs Limits::secure (the buffer), and
             // Limits::secure needs a Config that asks
  }
  std::uint8_t ids[8]{};
  for (std::uint32_t i = 0; i < cfg.codecs.len; ++i) {
    ids[i] = static_cast<std::uint8_t>(cfg.codecs.ids[i]);
  }
  tpp_link_config c = c_head<tpp_link_config>();
  c.names_prefix_digests = cfg.names.prefix_digests;
  c.codecs = ids;
  c.codecs_len = cfg.codecs.len;
  c.user = this;
  c.on_message = &LinkBase::on_message_c;
  c.on_request = &LinkBase::on_request_c;
  c.on_event = &LinkBase::on_event_c;
#if TPP_LINK_TRACE
  trace_.fn = cfg.trace, trace_.ctx = cfg.trace_ctx;
  c.on_trace = cfg.trace != nullptr ? &TraceHook::run : nullptr;
  c.trace_user = &trace_;
  c.trace_mask = static_cast<std::uint32_t>(cfg.trace_mask);
#endif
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
  parked_.bind(b.parked, b.parked_n, static_cast<std::uint32_t>(park_bytes(l)));
  c.names_count = cfg.names.count;
  c.names_digest = cfg.names.digest;
  c.schema_digest = cfg.schema_digest;
  const std::uint32_t need = tpp_link_state_size(&c);
  if (need == 0) {
    return;
  }
  if (need > b.state_n || tpp_link_wire_unit_size(&c) > b.tx_n || b.scratch_n == 0) {
    init_ = Status::BufferTooSmall;
    return;
  }
  init_ = Status::from_c(tpp_link_init(b.state, b.state_n, &c, &c_));
#if TPP_LINK_SECURITY
  if (init_.ok() && protect) {
    tpp_link_security s{};
    s.struct_size = static_cast<std::uint32_t>(sizeof s);
    s.abi_version = TPP_LINK_SECURITY_ABI_VERSION;
    s.crypto = cfg.security.crypto;
    s.user = cfg.security.user;
    s.key_for = cfg.security.key_for;
    s.scratch = reinterpret_cast<std::uint8_t*>(b.sec);
    s.scratch_len = b.sec_n;
    s.key_id = cfg.security.key_id;
    init_ = Status::from_c(tpp_link_security_enable(c_, &s));
    if (!init_.ok()) {  // never a link that was asked to protect and does not
      (void)tpp_link_deinit(c_);
      c_ = nullptr;
    }
  }
#endif
}

/** The definition of LinkBase::stop (documented in base.hpp). */
inline void LinkBase::stop() {
  if (c_ != nullptr) {
    (void)tpp_link_deinit(c_);
  }
  c_ = nullptr;
}

/** The definition of LinkEntry::up (documented in base_entry.hpp). */
inline Status LinkEntry::up(std::uint32_t nonce, std::uint64_t now) {
  now_ = now;
  return Status::from_c(tpp_link_transport_up(c_, nonce, now));
}

/** The definition of LinkBase::down (documented in base.hpp). */
inline Status LinkBase::down(std::uint64_t now) {
  now_ = now;
  const Status s = Status::from_c(tpp_link_transport_down(c_, now));
  if (s.ok()) {
    end_served(Rpc::Unavailable);  // Ev::Lost has told the calls of a session that
                                   // existed: this is for the rest
  }
  return s;
}

/** The definition of LinkBase::close (documented in base.hpp). */
inline Status LinkBase::close(std::uint32_t reason, std::uint64_t now) {
  now_ = now;
  const Status s = Status::from_c(tpp_link_close(c_, reason, now));
  if (s.ok()) {
    end_served(Rpc::Unavailable);  // a local close raises no Ev::Lost
  }
  return s;
}

/** The definition of LinkEntry::mtu_changed (documented in base_entry.hpp). */
inline Status LinkEntry::mtu_changed(std::uint32_t mtu, std::uint64_t now) {
  now_ = now;
  Status s;
  if (mtu > max_mtu_) {  // like the C core, enter first (the due timers run, BAD_STATE
                         // inside a callback), then refuse the size
    s = Status::from_c(tpp_link_tick(c_, now));
    if (s.ok()) {
      s = Status(Status::InvalidArgument);
    }
  } else {
    s = Status::from_c(tpp_link_set_mtu(c_, mtu, now));
  }
  unit_refused_ =
      s;  // kept for unit_status(): the next size that the link takes clears it
  return s;
}

/** The definition of LinkEntry::receive (documented in base_entry.hpp). */
inline Status LinkEntry::receive(std::span<const std::byte> bytes, std::uint64_t now) {
  now_ = now;
  const Status s = Status::from_c(
      tpp_link_receive(c_, reinterpret_cast<const std::uint8_t*>(bytes.data()),
                       static_cast<std::uint32_t>(bytes.size()), now));
  flush_consumes(now);  // the items that handlers took while the core counted them
  return s;
}

/** The definition of LinkEntry::tick (documented in base_entry.hpp). */
inline Status LinkEntry::tick(std::uint64_t now) {
  now_ = now;
  return Status::from_c(tpp_link_tick(c_, now));
}

/** The definition of LinkEntry::poll_send (documented in base_entry.hpp). */
inline Result<std::size_t> LinkEntry::poll_send(std::span<std::byte> out,
                                                std::uint64_t now) {
  std::uint32_t n = 0;
  now_ = now;
  const std::int32_t rc =
      tpp_link_poll_send(c_, reinterpret_cast<std::uint8_t*>(out.data()),
                         static_cast<std::uint32_t>(out.size()), &n, now);
  if (rc != TPP_LINK_OK) {
    return Status::from_c(rc);
  }
  return static_cast<std::size_t>(n);
}

/** The definition of LinkEntry::peer_info (documented in base_entry.hpp). */
inline Status LinkEntry::peer_info(tpp_link_peer_info& out) const {
  out = c_head<tpp_link_peer_info>();
  return Status::from_c(tpp_link_get_peer_info(c_, &out));
}

/** The definition of LinkEntry::counters (documented in base_entry.hpp). */
inline Status LinkEntry::counters(tpp_link_counters& out) const {
  out = c_head<tpp_link_counters>();
  return Status::from_c(tpp_link_get_counters(c_, &out));
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_CORE_HPP_
