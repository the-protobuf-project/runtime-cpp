// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/base_dispatch.hpp
 * The C callbacks of LinkBase (the handler table lookup, events, nonces, results) and the
 * sends that take already encoded bytes. The payload a handler is given is valid only
 * until it returns (api.md section 4); handlers decode it into a value at once.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_DISPATCH_HPP_
#define TPP_LINK_CPP_BASE_DISPATCH_HPP_

#include "tpp/link/cpp/base_core.hpp"
#include "tpp/link/cpp/base_table.hpp"

namespace tpp::link {

/** The result to give the C core for a handler's Status: WouldBlock is a refusal for now,
 * so it becomes Busy. @param s the handler's status @return the C result: TPP_LINK_E_BUSY
 * for WouldBlock, else the value of s */
inline std::int32_t handler_result(Status s) {
  return s == Status::WouldBlock ? TPP_LINK_E_BUSY : s.value();
}

/** The definition of LinkBase::on_message_c (documented in base.hpp). */
inline std::int32_t LinkBase::on_message_c(void* u, const tpp_link_message* m) {
  LinkBase& self = *static_cast<LinkBase*>(u);
  const Entry* e = self.find(m->id);
  if (e == nullptr || e->kind == Kind::Reserved) {
    return TPP_LINK_E_NO_HANDLER;
  }
  if (e->kind == Kind::Retired) {
    return TPP_LINK_E_UNKNOWN_ID;
  }
  if (e->kind != Kind::Topic) {
    return TPP_LINK_E_UNSUPPORTED;
  }
  const HandlerFn fn = e->fn;
  const Closure data = e->data;  // a copy: the handler may change the table
  return handler_result(fn(self, data, In{as_bytes_of(m->payload, m->payload_len), 0}));
}

/** The definition of LinkBase::on_request_c (documented in base.hpp). */
inline std::int32_t LinkBase::on_request_c(void* u, const tpp_link_request* r) {
  LinkBase& self = *static_cast<LinkBase*>(u);
  const Entry* e = self.find(r->id);
  if (e == nullptr || e->kind == Kind::Reserved) {
    return TPP_LINK_E_NO_HANDLER;
  }
  if (e->kind == Kind::Retired) {
    return TPP_LINK_E_UNKNOWN_ID;
  }
  if (e->kind == Kind::Stream) {
    return self.request_stream(*e, *r);
  }
  if (e->kind != Kind::Method) {
    return TPP_LINK_E_UNSUPPORTED;
  }
  const HandlerFn fn = e->fn;
  const Closure data = e->data;
  const Status st =
      fn(self, data, In{as_bytes_of(r->payload, r->payload_len), r->call_id});
  if (!st.ok()) {
    self.parked_.drop(r->call_id);  // a handler that refused the request has not answered
                                    // it: a reply it had parked is not sent
  }
  return handler_result(st);
}

/** The definition of LinkBase::on_event_c (documented in base.hpp). */
inline void LinkBase::on_event_c(void* u, const tpp_link_event* e) {
  LinkBase& self = *static_cast<LinkBase*>(u);
  self.stream_event(*e);
  if (self.ev_fn_ != nullptr) {
    self.ev_fn_(self.ev_data_, Event{static_cast<Ev>(e->code), e->arg, e->arg2});
  }
}

/** The definition of LinkBase::nonce_c (documented in base.hpp). */
inline std::uint32_t LinkBase::nonce_c(void* u) {
  return static_cast<LinkBase*>(u)->nonce_();
}

/** The definition of LinkBase::on_result_c (documented in base.hpp). */
inline void LinkBase::on_result_c(void* u, const tpp_link_result* r) {
  Pending* p = static_cast<Pending*>(u);
  const ResultFn fn = p->fn;
  const Closure data = p->data;  // a copy: the thunk may start a new call in this entry
  p->used = false;
  if (p->call_id != 0) {
    p->owner->streams_.release(
        false, p->call_id);  // the call is over: so is its slot, if it had one
  }
  if (fn != nullptr) {
    fn(data, *r);
  }
}

/** The definition of LinkBase::publish_bytes (documented in base.hpp). */
inline Status LinkBase::publish_bytes(std::uint32_t id, std::uint32_t channel, bool ack,
                                      std::span<const std::byte> b, Pending* p,
                                      std::uint64_t now) {
  const Entry* e = find(id);
  if (e != nullptr && e->kind == Kind::Retired) {
    return Status::UnknownId;
  }
  now_ = now;
  tpp_link_publish_args a = c_head<tpp_link_publish_args>();
  a.payload = reinterpret_cast<const std::uint8_t*>(b.data());
  a.payload_len = static_cast<std::uint32_t>(b.size());
  a.user = p;
  a.on_result = p != nullptr ? &LinkBase::on_result_c : nullptr;
  a.channel = channel;
  a.id = id;
  a.flags = ack ? TPP_LINK_PUB_ACK : 0u;
  return Status::from_c(tpp_link_publish(c_, &a, now));
}

/** The definition of LinkBase::call_bytes (documented in base.hpp). */
inline Status LinkBase::call_bytes(std::uint32_t id, std::uint32_t channel,
                                   std::uint32_t deadline_ms,
                                   std::span<const std::byte> b, Pending* p,
                                   std::uint32_t& call_id, std::uint64_t now) {
  const Entry* e = find(id);
  if (e != nullptr && e->kind == Kind::Retired) {
    return Status::UnknownId;
  }
  now_ = now;
  tpp_link_call_args a = c_head<tpp_link_call_args>();
  a.payload = reinterpret_cast<const std::uint8_t*>(b.data());
  a.payload_len = static_cast<std::uint32_t>(b.size());
  a.user = p;
  a.on_result = &LinkBase::on_result_c;
  a.channel = channel;
  a.id = id;
  a.deadline_ms = deadline_ms;
  return Status::from_c(tpp_link_call(c_, &a, &call_id, now));
}

/** The definition of LinkEntry::reply_bytes (documented in base_entry.hpp). */
inline Status LinkEntry::reply_bytes(std::uint32_t call_id, Rpc status,
                                     std::span<const std::byte> b) {
  const Status s = parked_.answer(c_, call_id, status, b,
                                  now_);  // the core's answer, or Ok when it refused and
                                          // the reply is kept (parked.hpp)
  if (s.ok()) {
    streams_.release(true, call_id);  // accepted or kept: the request stream is over
                                      // (spec.md section 7.3), and so is the slot
  }
  return s;
}

/** The definition of LinkEntry::reply (documented in base_entry.hpp). */
inline Status LinkEntry::reply(std::uint32_t call_id, Rpc status) {
  return reply_bytes(call_id, status, {});
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_DISPATCH_HPP_
