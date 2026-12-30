// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/base_stream.hpp
 * The members of LinkBase that are about streaming calls and are not templates: the four
 * sends of the C core (spec.md section 7.7) with the time kept, the slots of the calls,
 * and the REQUEST and items of a call given to its handler. The steps that the events of
 * the core run are in base_steps.hpp.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_STREAM_HPP_
#define TPP_LINK_CPP_BASE_STREAM_HPP_

#include "tpp/link/cpp/base_steps.hpp"

namespace tpp::link {

/** The definition of LinkEntry::send_item (documented in base_entry.hpp). */
inline Status LinkEntry::send_item(std::uint32_t call_id,
                                   std::span<const std::byte> payload,
                                   std::uint64_t now) {
  now_ = now;
  const Status r = Status::from_c(tpp_link_send_item(
      c_, call_id,
      payload.empty() ? nullptr : reinterpret_cast<const std::uint8_t*>(payload.data()),
      static_cast<std::uint32_t>(payload.size()), now));
  if (r == Status::WouldBlock) {
    mark_blocked(b_.pend, b_.pend_n,
                 call_id);  // RequestStreamCall::ready() says when to try again
  }
  return r;
}

/** The definition of LinkEntry::end (documented in base_entry.hpp). */
inline Status LinkEntry::end(std::uint32_t call_id, std::uint64_t now) {
  now_ = now;
  const Status r = Status::from_c(tpp_link_end(c_, call_id, now));
  if (r == Status::WouldBlock) {
    mark_blocked(b_.pend, b_.pend_n, call_id);
  }
  return r;
}

/** The definition of LinkEntry::send_ritem (documented in base_entry.hpp). */
inline Status LinkEntry::send_ritem(std::uint32_t call_id,
                                    std::span<const std::byte> payload,
                                    std::uint64_t now) {
  now_ = now;
  if (parked_.find(call_id) != nullptr) {
    return Status::NotFound;  // the handler answered the call (its reply is kept): no
                              // item goes after it
  }
  const Status r = Status::from_c(tpp_link_send_ritem(
      c_, call_id,
      payload.empty() ? nullptr : reinterpret_cast<const std::uint8_t*>(payload.data()),
      static_cast<std::uint32_t>(payload.size()), now));
  if (r == Status::WouldBlock) {
    streams_.mark_blocked(true, call_id);  // Step::Ready is owed at the next Ev::CanSend
  }
  return r;
}

/** The definition of LinkEntry::consume (documented in base_entry.hpp). */
inline Status LinkEntry::consume(Side side, std::uint32_t call_id, std::uint32_t n,
                                 std::uint64_t now) {
  now_ = now;
  return Status::from_c(
      tpp_link_consume(c_, static_cast<std::uint32_t>(side), call_id, n, now));
}

/** The definition of LinkEntry::take_slot (documented in base_entry.hpp). */
inline StreamSlot* LinkEntry::take_slot(bool callee, std::uint32_t call_id) {
  StreamSlot* s = streams_.take(callee, call_id);
  for (std::uint32_t i = 0; s == nullptr && i < streams_.size(); ++i) {
    StreamSlot& t = streams_.at(i);
    // consume asks for more than a call can hold, so it changes nothing: INVALID_ARGUMENT
    // says the call is open, NOT_FOUND that it is over
    if (t.call_id != 0 &&
        tpp_link_consume(c_, t.callee ? TPP_LINK_SIDE_CALLEE : TPP_LINK_SIDE_CALLER,
                         t.call_id, 256, now_) == TPP_LINK_E_NOT_FOUND) {
      t.used = false;
    }
  }
  return s != nullptr ? s : streams_.take(callee, call_id);
}

/** The definition of LinkEntry::stream_ready (documented in base_entry.hpp). */
inline Status LinkEntry::stream_ready() {
  if (streams_.size() == 0) {
    return Status::Unsupported;  // this side has no window (or the build has no
                                 // streaming)
  }
  tpp_link_peer_info pi{};
  const Status s = peer_info(pi);
  if (!s) {
    return s;
  }
  if (pi.state != TPP_LINK_STATE_OPEN) {
    return Status::NotOpen;
  }
  return pi.stream_window == 0 ? Status(Status::Unsupported) : Status(Status::Ok);
}

/** The definition of LinkBase::take_stream_call (documented in base.hpp). */
inline Status LinkBase::take_stream_call(bool want_slot, Pending*& p, StreamSlot*& s) {
  const Status r = stream_ready();
  if (!r) {
    return r;
  }
  p = take_pending();
  s = nullptr;
  if (p == nullptr) {
    return Status::WouldBlock;
  }
  if (want_slot) {
    s = take_slot(false, 0);
  }
  if (want_slot && s == nullptr) {
    p->used = false;
    return Status::WouldBlock;
  }
  return Status::Ok;
}

/** The definition of LinkEntry::stream_started (documented in base_entry.hpp). */
inline Status LinkEntry::stream_started(Status r, Pending* p, StreamSlot* s,
                                        std::uint32_t call_id) {
  if (!r) {
    p->used = false;
    if (s != nullptr) {
      s->used = false;
    }
    return r;
  }
  p->call_id = call_id;
  if (s != nullptr) {
    s->call_id = static_cast<std::uint16_t>(call_id);
  }
  return r;
}

/** The definition of LinkBase::request_stream (documented in base.hpp). */
inline std::int32_t LinkBase::request_stream(const Entry& e, const tpp_link_request& r) {
  StreamSlot* s = take_slot(true, r.call_id);
  if (s == nullptr) {
    return TPP_LINK_E_BUSY;  // the caller sends it again
  }
  s->id = static_cast<std::uint16_t>(r.id);
  const HandlerFn fn = e.fn;
  const Closure data = e.data;  // a copy: the handler may change the table
  const Status st =
      fn(*this, data, In{as_bytes_of(r.payload, r.payload_len), r.call_id, Step::Start});
  if (!st.ok()) {
    streams_.release(true, r.call_id),
        parked_.drop(r.call_id);  // refused: the call is not answered, a reply it had
                                  // parked is not sent
  }
  return handler_result(st);
}

/** The definition of LinkBase::deliver_item (documented in base.hpp). */
inline std::int32_t LinkBase::deliver_item(bool callee, const tpp_link_item* it) {
  StreamSlot* s = streams_.find(callee, it->call_id);
  if (s == nullptr) {
    return TPP_LINK_E_NO_HANDLER;
  }
  const Entry* e = callee ? find(s->id) : nullptr;
  const HandlerFn fn =
      callee ? (e != nullptr && e->kind == Kind::Stream ? e->fn : nullptr) : s->fn;
  if (fn == nullptr) {
    return TPP_LINK_E_NO_HANDLER;
  }
  const Closure data =
      callee ? e->data : s->data;  // a copy: the handler may change the table
  bool held = false;
  const Status r = fn(*this, data,
                      In{as_bytes_of(it->payload, it->payload_len), it->call_id,
                         Step::Item, Rpc::Ok, &held});
  s = streams_.find(
      callee,
      it->call_id);  // the handler may have answered the call, which ends its stream
  if (s != nullptr && r.ok() && !held) {
    ++s->taken;
  }
  return handler_result(r);
}
/** The definition of LinkBase::on_item_c (documented in base.hpp). */
inline std::int32_t LinkBase::on_item_c(void* u, const tpp_link_item* it) {
  return static_cast<LinkBase*>(u)->deliver_item(true, it);
}
/** The definition of LinkBase::on_ritem_c (documented in base.hpp). */
inline std::int32_t LinkBase::on_ritem_c(void* u, const tpp_link_item* it) {
  return static_cast<LinkBase*>(u)->deliver_item(false, it);
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_STREAM_HPP_
