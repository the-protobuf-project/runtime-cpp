// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/ports_stream.hpp
 * The ports of the three streaming shapes (generator.md 12.6): ClientStreamCaller,
 * ClientStreamCallee and ClientStreamPort (a request stream, one reply),
 * ServerStreamCaller, ServerStreamCallee and ServerStreamPort (one request, a reply
 * stream), BidiStreamCaller, BidiStreamCallee and BidiStreamPort (both). Each is a call
 * of LinkBase with the descriptor filled in; where a link has no stream window
 * (Limits::stream_window 0, or a build without streaming) Call and Serve answer
 * Unsupported, as LinkBase does. The deadline of a stream call covers the whole call, the
 * stream included.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_PORTS_STREAM_HPP_
#define TPP_LINK_CPP_PORTS_STREAM_HPP_

#include "tpp/link/cpp/service.hpp"
#include "tpp/link/cpp/typed_stream.hpp"

namespace tpp::link {

/** The caller of a method with a request stream of Item and one reply Rep. */
template <class Item, class Rep> class ClientStreamCaller {
 public:
  /** The caller of m on the link of b; deadline is the default of Call. @param b the
   * binding of the service to its link @param m the method @param deadline the deadline
   */
  constexpr ClientStreamCaller(Binding b, const RequestStreamMethod<Item, Rep>& m,
                               std::chrono::milliseconds deadline)
      : b_(b), m_(m), d_(deadline) {}
  /** Starts the call with the default deadline; done(const Outcome<Rep>&) runs once. The
   * handle sends the items with send, closes the stream with end, and ready() says when a
   * refused send can be tried again. @param done runs once at the end @param now the time
   * now, in ms @return the value, or the error as above */
  template <class F>
  [[nodiscard]] Result<tpp::link::RequestStreamCall<Item>> Call(const F& done,
                                                                std::uint64_t now) const {
    return Call(done, now, d_);
  }
  /** As above with the deadline of this call. @param done runs once at the end @param now
   * the time now, in ms @param deadline the deadline @return the value, or the error as
   * above */
  template <class F>
  [[nodiscard]] Result<tpp::link::RequestStreamCall<Item>> Call(
      const F& done, std::uint64_t now, std::chrono::milliseconds deadline) const {
    if (!b_.status) {
      return b_.status;
    }
    return b_.link->call(m_, deadline_ms(deadline), done, now);
  }

 private:
  Binding b_;                         ///< The link and the result of Use.
  RequestStreamMethod<Item, Rep> m_;  ///< The id and the channel.
  std::chrono::milliseconds d_;       ///< The default deadline.
};

/** The callee of a method with a request stream. */
template <class Item, class Rep> class ClientStreamCallee {
 public:
  /** The callee of m on the link of b. @param b the binding of the service to its link
   * @param m the method */
  constexpr ClientStreamCallee(Binding b, const RequestStreamMethod<Item, Rep>& m)
      : b_(b), m_(m) {}
  /** Installs f(Incoming<Item>&, Reply<Rep>), run for Step::Start, each Step::Item,
   * Step::End (which it answers) and Step::Ended; InvalidArgument when the id is served
   * already. @param f the handler @return Status::Ok, or the error as above */
  template <class F> Status Serve(const F& f) const {
    return b_.status ? b_.link->serve(m_, f) : b_.status;
  }

 private:
  Binding b_;                         ///< The link and the result of Use.
  RequestStreamMethod<Item, Rep> m_;  ///< The id and the channel.
};

/** A method with a request stream, of a service generated with role=both. */
template <class Item, class Rep>
class ClientStreamPort
    : public ClientStreamCaller<Item, Rep>,
      public ClientStreamCallee<Item, Rep> {  // NOLINT(misc-multiple-inheritance):
                                              // role=both is the two roles
 public:
  /** The port of m on the link of b; deadline is the default of Call. @param b the
   * binding of the service to its link @param m the method @param deadline the deadline
   */
  constexpr ClientStreamPort(Binding b, const RequestStreamMethod<Item, Rep>& m,
                             std::chrono::milliseconds deadline)
      : ClientStreamCaller<Item, Rep>(b, m, deadline),
        ClientStreamCallee<Item, Rep>(b, m) {}
};

/** The caller of a method with one request Req and a reply stream of Item. */
template <class Req, class Item> class ServerStreamCaller {
 public:
  /** The caller of m on the link of b; deadline is the default of Call. @param b the
   * binding of the service to its link @param m the method @param deadline the deadline
   */
  constexpr ServerStreamCaller(Binding b, const ReplyStreamMethod<Req, Item>& m,
                               std::chrono::milliseconds deadline)
      : b_(b), m_(m), d_(deadline) {}
  /** Calls with the default deadline: items(Incoming<Item>&) runs for each reply item (Ok
   * = taken), done(Rpc) once at the end. @param req the request @param items runs for
   * each reply item @param done runs once at the end @param now the time now, in ms
   * @return the value, or the error as above */
  template <class FI, class FD>
  [[nodiscard]] Result<tpp::link::Call> Call(const Req& req, const FI& items,
                                             const FD& done, std::uint64_t now) const {
    return Call(req, items, done, now, d_);
  }
  /** As above with the deadline of this call. @param req the request @param items runs
   * for each reply item @param done runs once at the end @param now the time now, in ms
   * @param deadline the deadline @return the value, or the error as above */
  template <class FI, class FD>
  [[nodiscard]] Result<tpp::link::Call> Call(const Req& req, const FI& items,
                                             const FD& done, std::uint64_t now,
                                             std::chrono::milliseconds deadline) const {
    if (!b_.status) {
      return b_.status;
    }
    return b_.link->call(m_, req, deadline_ms(deadline), items, done, now);
  }

 private:
  Binding b_;                       ///< The link and the result of Use.
  ReplyStreamMethod<Req, Item> m_;  ///< The id and the channel.
  std::chrono::milliseconds d_;     ///< The default deadline.
};

/** The callee of a method with a reply stream. */
template <class Req, class Item> class ServerStreamCallee {
 public:
  /** The callee of m on the link of b. @param b the binding of the service to its link
   * @param m the method */
  constexpr ServerStreamCallee(Binding b, const ReplyStreamMethod<Req, Item>& m)
      : b_(b), m_(m) {}
  /** Installs f(Incoming<Req>&, StreamReply<Item>), run for Step::Start (the request),
   * Step::Failed, Step::Ended and, after a refused send, Step::Ready; InvalidArgument
   * when the id is served already. @param f the handler @return Status::Ok, or the error
   * as above */
  template <class F> Status Serve(const F& f) const {
    return b_.status ? b_.link->serve(m_, f) : b_.status;
  }

 private:
  Binding b_;                       ///< The link and the result of Use.
  ReplyStreamMethod<Req, Item> m_;  ///< The id and the channel.
};

/** A method with a reply stream, of a service generated with role=both. */
template <class Req, class Item>
class ServerStreamPort
    : public ServerStreamCaller<Req, Item>,
      public ServerStreamCallee<Req, Item> {  // NOLINT(misc-multiple-inheritance):
                                              // role=both is the two roles
 public:
  /** The port of m on the link of b; deadline is the default of Call. @param b the
   * binding of the service to its link @param m the method @param deadline the deadline
   */
  constexpr ServerStreamPort(Binding b, const ReplyStreamMethod<Req, Item>& m,
                             std::chrono::milliseconds deadline)
      : ServerStreamCaller<Req, Item>(b, m, deadline),
        ServerStreamCallee<Req, Item>(b, m) {}
};

/** The caller of a method with a request stream of ReqItem and a reply stream of RepItem.
 */
template <class ReqItem, class RepItem> class BidiStreamCaller {
 public:
  /** The caller of m on the link of b; deadline is the default of Call. @param b the
   * binding of the service to its link @param m the method @param deadline the deadline
   */
  constexpr BidiStreamCaller(Binding b, const BothStreamsMethod<ReqItem, RepItem>& m,
                             std::chrono::milliseconds deadline)
      : b_(b), m_(m), d_(deadline) {}
  /** Calls with the default deadline: items(Incoming<RepItem>&) runs for each reply item,
   * done(Rpc) once; the handle sends the request items and ends the stream. @param items
   * runs for each reply item @param done runs once at the end @param now the time now, in
   * ms @return the value, or the error as above */
  template <class FI, class FD>
  [[nodiscard]] Result<tpp::link::RequestStreamCall<ReqItem>> Call(
      const FI& items, const FD& done, std::uint64_t now) const {
    return Call(items, done, now, d_);
  }
  /** As above with the deadline of this call. @param items runs for each reply item
   * @param done runs once at the end @param now the time now, in ms @param deadline the
   * deadline @return the value, or the error as above */
  template <class FI, class FD>
  [[nodiscard]] Result<tpp::link::RequestStreamCall<ReqItem>> Call(
      const FI& items, const FD& done, std::uint64_t now,
      std::chrono::milliseconds deadline) const {
    if (!b_.status) {
      return b_.status;
    }
    return b_.link->call(m_, deadline_ms(deadline), items, done, now);
  }

 private:
  Binding b_;                              ///< The link and the result of Use.
  BothStreamsMethod<ReqItem, RepItem> m_;  ///< The id and the channel.
  std::chrono::milliseconds d_;            ///< The default deadline.
};

/** The callee of a method with both streams. */
template <class ReqItem, class RepItem> class BidiStreamCallee {
 public:
  /** The callee of m on the link of b. @param b the binding of the service to its link
   * @param m the method */
  constexpr BidiStreamCallee(Binding b, const BothStreamsMethod<ReqItem, RepItem>& m)
      : b_(b), m_(m) {}
  /** Installs f(Incoming<ReqItem>&, StreamReply<RepItem>), run for every Step
   * (Step::Ready after a refused send); InvalidArgument when the id is served already.
   * @param f the handler @return Status::Ok, or the error as above */
  template <class F> Status Serve(const F& f) const {
    return b_.status ? b_.link->serve(m_, f) : b_.status;
  }

 private:
  Binding b_;                              ///< The link and the result of Use.
  BothStreamsMethod<ReqItem, RepItem> m_;  ///< The id and the channel.
};

/** A method with both streams, of a service generated with role=both. */
template <class ReqItem, class RepItem>
class BidiStreamPort
    : public BidiStreamCaller<ReqItem, RepItem>,
      public BidiStreamCallee<ReqItem, RepItem> {  // NOLINT(misc-multiple-inheritance):
                                                   // role=both is the two roles
 public:
  /** The port of m on the link of b; deadline is the default of Call. @param b the
   * binding of the service to its link @param m the method @param deadline the deadline
   */
  constexpr BidiStreamPort(Binding b, const BothStreamsMethod<ReqItem, RepItem>& m,
                           std::chrono::milliseconds deadline)
      : BidiStreamCaller<ReqItem, RepItem>(b, m, deadline),
        BidiStreamCallee<ReqItem, RepItem>(b, m) {}
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_PORTS_STREAM_HPP_
