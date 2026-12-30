// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/base_handlers.hpp
 * LinkHandlers: the handler table of LinkBase (base.hpp), the members that fill and read
 * it, and the event handler. LinkBase inherits it privately and names the public ones in
 * its own public part, so they are called on a link as before.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_HANDLERS_HPP_
#define TPP_LINK_CPP_BASE_HANDLERS_HPP_

#include <cstdint>
#include <span>

#include "tpp/link/cpp/base_entry.hpp"
#include "tpp/link/cpp/closure.hpp"
#include "tpp/link/cpp/forward.hpp"
#include "tpp/link/cpp/status.hpp"
#include "tpp/link/cpp/types.hpp"

namespace tpp::link {

/** The handler table of a link and the members that fill and read it: a private base of
 * LinkBase, which alone makes one. */
class LinkHandlers : protected LinkEntry {
 public:
  /** Sets the one event handler: f(const Event&), a small trivially copyable callable.
   * Replaces the previous one. @param f the handler @return Status::Ok, or the error */
  template <class F> Status on_event(const F& f);
  /** Handles publishes of topic t: f(const T&) returns Status (or void). Replaces the
   * handler of t; InvalidArgument when the id has another kind of handler. An id with no
   * entry is answered NoHandler. @param t the topic @param f the handler @return
   * Status::Ok, or the error */
  template <class T, class F> Status on(const Topic<T>& t, const F& f);
  /** Serves method m: f(const Req&, Reply<Rep>) returns Status; Status::Busy asks the
   * caller to send it again. InvalidArgument, and the first handler kept, when the id has
   * a handler already. @param m the method @param f the handler @return Status::Ok, or
   * the error */
  template <class Req, class Rep, class F>
  Status serve(const Method<Req, Rep>& m, const F& f);
  /** Serves a method whose request is a stream: f(Incoming<Item>&, Reply<Rep>) is run for
   * Step::Start, each Step::Item (Ok = taken) and Step::End, which it answers, or
   * Step::Ended once if the call ends first. @param m the method @param f the handler
   * @return Status::Ok, or the error */
  template <class Item, class Rep, class F>
  Status serve(const RequestStreamMethod<Item, Rep>& m, const F& f);
  /** Serves a method whose reply is a stream: f(Incoming<Req>&, StreamReply<Item>) is run
   * for Step::Start (the request), Step::Failed, Step::Ready after a refused send, finish
   * or fail, and Step::Ended once if it ends without finish() or fail(). @param m the
   * method @param f the handler @return Status::Ok, or the error */
  template <class Req, class Item, class F>
  Status serve(const ReplyStreamMethod<Req, Item>& m, const F& f);
  /** Serves a method with both streams: f(Incoming<ReqItem>&, StreamReply<RepItem>) is
   * run for every Step; Step::Ended once if the call ends without its finish() or fail().
   * @param m the method @param f the handler @return Status::Ok, or the error */
  template <class ReqItem, class RepItem, class F>
  Status serve(const BothStreamsMethod<ReqItem, RepItem>& m, const F& f);
  /** Retires each id of retired (one retired already costs no entry) and reserves one
   * entry for each of ids (distinct), which a later on or serve takes; until then it
   * answers NoHandler. All or nothing: BufferTooSmall for lack of room, InvalidArgument
   * when an id is reserved or has a handler (a second Use of a service), UnknownId when
   * an id of ids is retired. @param ids the ids to reserve @param retired the ids to
   * retire @return Status::Ok, or the error */
  Status reserve(std::span<const std::uint32_t> ids,
                 std::span<const std::uint32_t> retired = {});
  /** Marks id retired, a local mark: a send of it returns UnknownId and an arriving one
   * is answered UnknownId. Uses a table entry. @param id the id @return Status::Ok, or
   * the error */
  Status retire(std::uint32_t id);

 protected:
  LinkHandlers() = default;  ///< Made by LinkBase only.
  /// The entry of id, or null. @param id the id @return the entry, or null
  Entry* find(std::uint32_t id);
  /// The entry for id as kind: its own, or a free one; an error for a bad or retired id,
  /// or a full table. @param id the id @param kind the kind of the entry @param out
  /// receives the entry @return Status::Ok, or the error
  Status claim(std::uint32_t id, Kind kind, Entry*& out);
  /// Fills the handler table entry of a streaming method (serve). @param id the method's
  /// id @param fn the handler thunk @param f the handler @return Status::Ok, or the error
  /// of claim
  template <class F> Status bind_stream(std::uint32_t id, HandlerFn fn, const F& f);
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_HANDLERS_HPP_
