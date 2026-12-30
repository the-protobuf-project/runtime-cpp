// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/typed_stream.hpp
 * The three streaming method shapes (spec.md section 7.7, the table of conventions): the
 * thunks that decode an item and run the stored callable, and the definitions of
 * LinkBase::serve and LinkBase::call for RequestStreamMethod, ReplyStreamMethod and
 * BothStreamsMethod. consume is the layer's: an item that a handler answers Ok with is
 * consumed when the core has counted it (LinkBase::receive), unless the handler called
 * Incoming::keep.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_TYPED_STREAM_HPP_
#define TPP_LINK_CPP_TYPED_STREAM_HPP_

#include "tpp/link/cpp/stream_call.hpp"
#include "tpp/link/cpp/typed.hpp"

namespace tpp::link {

/** Runs f(v) or f(v, out) and gives its Status; a callable that returns nothing answers
 * Ok. @param f the callable @param a its arguments: the value, and the reply when it has
 * one @return the status f gives, or Ok when it gives nothing */
template <class F, class... A> Status run_stream(const F& f, A&&... a) {
  if constexpr (std::is_void_v<std::invoke_result_t<const F&, A&...>>) {
    f(a...);
    return Status::Ok;
  } else {
    return f(a...);
  }
}

/**
 * The thunk of the handler of a served streaming method: fills an Incoming<T> from the
 step (decoding the item of Step::Item, and the request of
 * Step::Start when StartCarries), then runs f(Incoming<T>&, Out). The REQUEST of a method
 with a request stream has no payload (a payload is InvalidArgument).
 @param l the link @param c the closure of the handler @param in the step of the call
 @return Status::Ok, or the error as above */
template <class T, class Out, class F, bool StartCarries>
Status serve_stream_thunk(LinkBase& l, const Closure& c, const In& in) {
  Result<T> d(Status::InvalidArgument);
  Incoming<T> v;
  v.step = in.step, v.call_id = in.call_id, v.status = in.status;
  if (in.step == Step::Item || (StartCarries && in.step == Step::Start)) {
    d = CodecFor<T>::decode(in.payload);
    if (!d) {
      return Status::InvalidArgument;
    }
    v.value = &d.value();
  } else if (in.step == Step::Start && !in.payload.empty()) {
    return Status::InvalidArgument;
  }
  const Status s = run_stream(c.as<F>(), v, Out(&l, in.call_id));
  if (in.held != nullptr) {
    *in.held = v.held;
  }
  return s;
}

/** The thunk of the handler of the reply items of an issued call: decode, then run
 * f(Incoming<Item>&). @param c the closure of the handler @param in the item @return
 * Status::Ok, or the error as above */
template <class Item, class F>
Status caller_item_thunk(LinkBase&, const Closure& c, const In& in) {
  Result<Item> d = CodecFor<Item>::decode(in.payload);
  if (!d) {
    return Status::InvalidArgument;
  }
  Incoming<Item> v;
  v.step = Step::Item, v.call_id = in.call_id, v.value = &d.value();
  const Status s = run_stream(c.as<F>(), v);
  if (in.held != nullptr) {
    *in.held = v.held;
  }
  return s;
}

/** The definition of LinkHandlers::bind_stream (documented in base_handlers.hpp). */
template <class F>
Status LinkHandlers::bind_stream(std::uint32_t id, HandlerFn fn, const F& f) {
  if (streams_.size() == 0) {
    return Status::Unsupported;  // this link has no window: it could not take an item
  }
  Entry* e = nullptr;
  const Status s = claim(id, Kind::Stream, e);
  if (s) {
    e->fn = fn;
    e->data.store(f);
  }
  return s;
}

/** The definition of LinkHandlers::serve for a method with a request stream (documented
 * where it is declared). */
template <class Item, class Rep, class F>
Status LinkHandlers::serve(const RequestStreamMethod<Item, Rep>& m, const F& f) {
  static_assert(Decodable<Item> && Encodable<Rep>,
                "specialise CodecFor<Item> with decode and CodecFor<Rep> with encode");
  static_assert(Storable<F> && std::is_invocable_v<const F&, Incoming<Item>&, Reply<Rep>>,
                "a request stream handler is f(Incoming<Item>&, Reply<Rep>), small and "
                "trivially copyable");
  return bind_stream(m.id, &serve_stream_thunk<Item, Reply<Rep>, F, false>, f);
}

/** The definition of LinkHandlers::serve for a method with a reply stream (documented
 * where it is declared). */
template <class Req, class Item, class F>
Status LinkHandlers::serve(const ReplyStreamMethod<Req, Item>& m, const F& f) {
  static_assert(Decodable<Req> && Encodable<Item>,
                "specialise CodecFor<Req> with decode and CodecFor<Item> with encode");
  static_assert(
      Storable<F> && std::is_invocable_v<const F&, Incoming<Req>&, StreamReply<Item>>,
      "a reply stream handler is f(Incoming<Req>&, StreamReply<Item>), small and "
      "trivially copyable");
  return bind_stream(m.id, &serve_stream_thunk<Req, StreamReply<Item>, F, true>, f);
}

/** The definition of LinkHandlers::serve for a method with both streams (documented where
 * it is declared). */
template <class ReqItem, class RepItem, class F>
Status LinkHandlers::serve(const BothStreamsMethod<ReqItem, RepItem>& m, const F& f) {
  static_assert(
      Decodable<ReqItem> && Encodable<RepItem>,
      "specialise CodecFor<ReqItem> with decode and CodecFor<RepItem> with encode");
  static_assert(
      Storable<F> &&
          std::is_invocable_v<const F&, Incoming<ReqItem>&, StreamReply<RepItem>>,
      "a handler of both streams is f(Incoming<ReqItem>&, StreamReply<RepItem>), small "
      "and trivially copyable");
  return bind_stream(m.id, &serve_stream_thunk<ReqItem, StreamReply<RepItem>, F, false>,
                     f);
}

/** The definition of LinkBase::call for a method with a request stream (documented where
 * it is declared). */
template <class Item, class Rep, class F>
Result<RequestStreamCall<Item>> LinkBase::call(const RequestStreamMethod<Item, Rep>& m,
                                               std::uint32_t deadline_ms, const F& done,
                                               std::uint64_t now) {
  static_assert(Encodable<Item> && Decodable<Rep>,
                "specialise CodecFor<Item> with encode and CodecFor<Rep> with decode");
  static_assert(Storable<F> && std::is_invocable_v<const F&, const Outcome<Rep>&>,
                "a call handler is f(const Outcome<Rep>&), small and trivially copyable");
  Pending* p = nullptr;
  StreamSlot* s = nullptr;
  if (const Status r = take_stream_call(false, p, s); !r) {
    return r;
  }
  p->fn = &call_thunk<Rep, F>;
  p->data.store(done);
  std::uint32_t id = 0;
  const Status sent = call_bytes(m.id, m.channel, deadline_ms, {}, p, id,
                                 now);  // a statement of its own: it writes id
  if (const Status r = stream_started(sent, p, nullptr, id); !r) {
    return r;
  }
  return RequestStreamCall<Item>(Call(this, p, id), this);
}

/** The definition of LinkBase::call for a method with a reply stream (documented where it
 * is declared). */
template <class Req, class Item, class FI, class FD>
Result<Call> LinkBase::call(const ReplyStreamMethod<Req, Item>& m, const Req& req,
                            std::uint32_t deadline_ms, const FI& items, const FD& done,
                            std::uint64_t now) {
  static_assert(Encodable<Req> && Decodable<Item>,
                "specialise CodecFor<Req> with encode and CodecFor<Item> with decode");
  static_assert(Storable<FI> && std::is_invocable_v<const FI&, Incoming<Item>&>,
                "an item handler is f(Incoming<Item>&), small and trivially copyable");
  static_assert(Storable<FD> && std::is_invocable_v<const FD&, Rpc>,
                "a done handler is f(Rpc), small and trivially copyable");
  const Result<std::span<const std::byte>> b = encode(req);
  if (!b) {
    return b.status();
  }
  Pending* p = nullptr;
  StreamSlot* s = nullptr;
  if (const Status r = take_stream_call(true, p, s); !r) {
    return r;
  }
  p->fn = &status_thunk<FD>;
  p->data.store(done);
  s->fn = &caller_item_thunk<Item, FI>;
  s->data.store(items);
  std::uint32_t id = 0;
  const Status sent = call_bytes(m.id, m.channel, deadline_ms, b.value(), p, id,
                                 now);  // a statement of its own: it writes id
  if (const Status r = stream_started(sent, p, s, id); !r) {
    return r;
  }
  return Call(this, p, id);
}

/** The definition of LinkBase::call for a method with both streams (documented where it
 * is declared). */
template <class ReqItem, class RepItem, class FI, class FD>
Result<RequestStreamCall<ReqItem>> LinkBase::call(
    const BothStreamsMethod<ReqItem, RepItem>& m, std::uint32_t deadline_ms,
    const FI& items, const FD& done, std::uint64_t now) {
  static_assert(
      Encodable<ReqItem> && Decodable<RepItem>,
      "specialise CodecFor<ReqItem> with encode and CodecFor<RepItem> with decode");
  static_assert(Storable<FI> && std::is_invocable_v<const FI&, Incoming<RepItem>&>,
                "an item handler is f(Incoming<RepItem>&), small and trivially copyable");
  static_assert(Storable<FD> && std::is_invocable_v<const FD&, Rpc>,
                "a done handler is f(Rpc), small and trivially copyable");
  Pending* p = nullptr;
  StreamSlot* s = nullptr;
  if (const Status r = take_stream_call(true, p, s); !r) {
    return r;
  }
  p->fn = &status_thunk<FD>;
  p->data.store(done);
  s->fn = &caller_item_thunk<RepItem, FI>;
  s->data.store(items);
  std::uint32_t id = 0;
  const Status sent = call_bytes(m.id, m.channel, deadline_ms, {}, p, id,
                                 now);  // a statement of its own: it writes id
  if (const Status r = stream_started(sent, p, s, id); !r) {
    return r;
  }
  return RequestStreamCall<ReqItem>(Call(this, p, id), this);
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_TYPED_STREAM_HPP_
