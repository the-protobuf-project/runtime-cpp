// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/typed.hpp
 * The templates of LinkBase: on, serve, publish, call, reply, on_event and ping, with the
 * thunks that decode a payload into a value and run the stored callable. The callables
 * are checked at compile time: small, trivially copyable, with the right signature.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_TYPED_HPP_
#define TPP_LINK_CPP_TYPED_HPP_

#include <concepts>
#include <cstring>

#include "tpp/link/cpp/call.hpp"

namespace tpp::link {

/** The thunk of a topic handler: decode, then run f(const T&); a payload that does not
 * decode is answered InvalidArgument (MALFORMED). @param c the closure of the handler
 * @param in the payload of the message @return Status::Ok, or the error as above */
template <class T, class F>
Status topic_thunk(LinkBase&, const Closure& c, const In& in) {
  Result<T> v = CodecFor<T>::decode(in.payload);
  if (!v) {
    return Status::InvalidArgument;
  }
  if constexpr (std::is_void_v<std::invoke_result_t<const F&, const T&>>) {
    c.as<F>()(v.value());
    return Status::Ok;
  } else {
    return c.as<F>()(v.value());
  }
}

/** The thunk of a method handler: decode the request, then run f(const Req&, Reply<Rep>).
 * @param l the link @param c the closure of the handler @param in the request of the call
 * @return Status::Ok, or the error as above */
template <class Req, class Rep, class F>
Status method_thunk(LinkBase& l, const Closure& c, const In& in) {
  Result<Req> v = CodecFor<Req>::decode(in.payload);
  if (!v) {
    return Status::InvalidArgument;
  }
  if constexpr (std::is_void_v<std::invoke_result_t<const F&, const Req&, Reply<Rep>>>) {
    c.as<F>()(v.value(), Reply<Rep>(&l, in.call_id));
    return Status::Ok;
  } else {
    return c.as<F>()(v.value(), Reply<Rep>(&l, in.call_id));
  }
}

/** The thunk of a call's result: decode the reply when the status is Ok, then run f(const
 * Outcome<Rep>&). @param c the closure of the handler @param r the result of the call */
template <class Rep, class F>
void call_thunk(const Closure& c, const tpp_link_result& r) {
  Outcome<Rep> out;
  out.status = static_cast<Rpc>(r.status);
  if (r.status == TPP_LINK_OK) {
    Result<Rep> v = CodecFor<Rep>::decode(as_bytes_of(r.payload, r.payload_len));
    if (v) {
      out.value = std::move(v.value());
    } else {
      out.status = Rpc::Internal;
    }
  } else if (r.payload_len > 0 &&
             r.payload_len <=
                 kMaxReason) {  // the detail of a failure is its reason, when it is short
                                // enough to be one (no detail: no payload pointer)
    std::memcpy(out.reason_text.data(), r.payload, r.payload_len);
    out.reason_size = static_cast<std::uint8_t>(r.payload_len);
  }
  c.as<F>()(out);
}

/** The thunk of the result of an acknowledged publish or a ping: run f(Rpc). @param c the
 * closure of the handler @param r the result of the publish or ping */
template <class F> void status_thunk(const Closure& c, const tpp_link_result& r) {
  c.as<F>()(static_cast<Rpc>(r.status));
}

/** The thunk of an event: run f(const Event&). @param c the closure of the handler
 * @param e the event */
template <class F> void event_thunk(const Closure& c, const Event& e) {
  c.as<F>()(e);
}

/** The definition of LinkHandlers::on_event (documented where it is declared). */
template <class F> Status LinkHandlers::on_event(const F& f) {
  static_assert(Storable<F> && std::is_invocable_v<const F&, const Event&>,
                "an event handler is f(const Event&), small and trivially copyable");
  ev_data_.store(f);
  ev_fn_ = &event_thunk<F>;
  return Status::Ok;
}

/** The definition of LinkBase::ping (documented where it is declared). */
template <class F> Status LinkBase::ping(const F& f, std::uint64_t now) {
  static_assert(Storable<F> && std::is_invocable_v<const F&, Rpc>,
                "a ping handler is f(Rpc), small and trivially copyable");
  if (ping_.used) {
    return Status::WouldBlock;
  }
  ping_ = Pending{this, &status_thunk<F>, {}, 0, true};
  ping_.data.store(f);
  now_ = now;
  const Status s = Status::from_c(tpp_link_ping(c_, &ping_, &LinkBase::on_result_c, now));
  if (!s) {
    ping_.used = false;
  }
  return s;
}

/** The definition of LinkHandlers::on (documented where it is declared). */
template <class T, class F> Status LinkHandlers::on(const Topic<T>& t, const F& f) {
  static_assert(Decodable<T>, "specialise CodecFor<T> with decode");
  static_assert(Storable<F> && std::is_invocable_v<const F&, const T&>,
                "a topic handler is f(const T&), small and trivially copyable");
  Entry* e = nullptr;
  const Status s = claim(t.id, Kind::Topic, e);
  if (s) {
    e->fn = &topic_thunk<T, F>;
    e->data.store(f);
  }
  return s;
}

/** The definition of LinkHandlers::serve (documented where it is declared). */
template <class Req, class Rep, class F>
Status LinkHandlers::serve(const Method<Req, Rep>& m, const F& f) {
  static_assert(Decodable<Req> && Encodable<Rep>,
                "specialise CodecFor<Req> with decode and CodecFor<Rep> with encode");
  static_assert(
      Storable<F> && std::is_invocable_v<const F&, const Req&, Reply<Rep>>,
      "a method handler is f(const Req&, Reply<Rep>), small and trivially copyable");
  Entry* e = nullptr;
  const Status s = claim(m.id, Kind::Method, e);
  if (s) {
    e->fn = &method_thunk<Req, Rep, F>;
    e->data.store(f);
  }
  return s;
}

/** The definition of LinkEntry::encode (documented where it is declared). */
template <class T> Result<std::span<const std::byte>> LinkEntry::encode(const T& v) {
  static_assert(Encodable<T>, "specialise CodecFor<T> with encode");
  Result<std::size_t> n =
      CodecFor<T>::encode(v, std::span<std::byte>(b_.scratch, b_.scratch_n));
  if (!n) {
    return n.status() == Status::BufferTooSmall ? Status(Status::TooLarge) : n.status();
  }
  if (n.value() > b_.scratch_n) {
    return Status::TooLarge;
  }
  return std::span<const std::byte>(b_.scratch, n.value());
}

/** The definition of LinkBase::publish (documented where it is declared). */
template <class T>
Status LinkBase::publish(const Topic<T>& t, const T& v, std::uint64_t now) {
  const Result<std::span<const std::byte>> b = encode(v);
  return b ? publish_bytes(t.id, t.channel, t.acknowledged, b.value(), nullptr, now)
           : b.status();
}

/** The definition of LinkBase::publish (documented where it is declared). */
template <class T, class F>
Status LinkBase::publish(const Topic<T>& t, const T& v, std::uint64_t now,
                         const F& done) {
  static_assert(Storable<F> && std::is_invocable_v<const F&, Rpc>,
                "a publish result handler is f(Rpc), small and trivially copyable");
  if (!t.acknowledged) {
    return publish(t, v, now);
  }
  const Result<std::span<const std::byte>> b = encode(v);
  if (!b) {
    return b.status();
  }
  Pending* p = take_pending();
  if (p == nullptr) {
    return Status::WouldBlock;
  }
  p->fn = &status_thunk<F>;
  p->data.store(done);
  const Status s = publish_bytes(t.id, t.channel, true, b.value(), p, now);
  if (!s) {
    p->used = false;
  }
  return s;
}

/** The definition of LinkBase::call (documented where it is declared). */
template <class Req, class Rep, class F>
Result<Call> LinkBase::call(const Method<Req, Rep>& m, const Req& req,
                            std::uint32_t deadline_ms, const F& done, std::uint64_t now) {
  static_assert(Decodable<Rep>, "specialise CodecFor<Rep> with decode");
  static_assert(Storable<F> && std::is_invocable_v<const F&, const Outcome<Rep>&>,
                "a call handler is f(const Outcome<Rep>&), small and trivially copyable");
  const Result<std::span<const std::byte>> b = encode(req);
  if (!b) {
    return b.status();
  }
  Pending* p = take_pending();
  if (p == nullptr) {
    return Status::WouldBlock;
  }
  p->fn = &call_thunk<Rep, F>;
  p->data.store(done);
  std::uint32_t id = 0;
  const Status s = call_bytes(m.id, m.channel, deadline_ms, b.value(), p, id, now);
  if (!s) {
    p->used = false;
    return s;
  }
  p->call_id = id;
  return Call(this, p, id);
}

/** The definition of LinkBase::reply (documented where it is declared). */
template <class T> Status LinkBase::reply(std::uint32_t call_id, Rpc status, const T& v) {
  const Result<std::span<const std::byte>> b = encode(v);
  return b ? reply_bytes(call_id, status, b.value()) : b.status();
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_TYPED_HPP_
