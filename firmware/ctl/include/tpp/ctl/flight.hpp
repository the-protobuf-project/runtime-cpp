// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/include/tpp/ctl/flight.hpp flight.hpp: one call on its way, of any
 * of the four kinds. The generated client starts it with the caller that Link's generated
 * service gives for the method; the type of that caller chooses the function here.
 * @ingroup fw_ctl */
#ifndef TPP_CTL_FLIGHT_HPP_
#define TPP_CTL_FLIGHT_HPP_

#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <utility>

#include "tpp/ctl/message.hpp"

namespace tpp::ctl {

/// One call. It must stay where it is until the call has ended: Link's callbacks point to
/// it.
class Flight {
 public:
  /// A call of this method. A timeout of 0 is the one that Link's rules give the method.
  /// print gets each reply as a line. @param method the method @param request the request
  /// @param timeout the timeout, 0 for the rule of the method @param print prints each
  /// line of the answer
  Flight(const MethodRow& method, Memory request, std::chrono::milliseconds timeout,
         std::function<void(const std::string&)> print)
      : method_(method),
        request_(std::move(request)),
        timeout_(timeout),
        print_(std::move(print)) {}
  Flight(const Flight&) = delete;             ///< Not copied.
  Flight& operator=(const Flight&) = delete;  ///< Not assigned.
  /// Gives up a call that has not ended, while everything it writes to is still there.
  ~Flight() {
    send = nullptr;
    end = nullptr;
    cancel = nullptr;
  }

  /// Starts a call with one request and one reply. @param caller the caller of the method
  /// @return Ok, or why the call did not start
  template <class Req, class Rep>
  link::Status Start(const link::UnaryCaller<Req, Rep>& caller) {
    Flight* self = this;
    const auto ended = [self](const link::Outcome<Rep>& o) {
      self->End(o.status, &o.value);
    };
    return Keep(timeout_.count() > 0 ? caller.Call(Request<Req>(), ended, now, timeout_)
                                     : caller.Call(Request<Req>(), ended, now));
  }
  /// Starts a call with one request and a stream of replies. @param caller the caller of
  /// the method @return Ok, or why the call did not start
  template <class Req, class Item>
  link::Status Start(const link::ServerStreamCaller<Req, Item>& caller) {
    Flight* self = this;
    const auto ended = [self](link::Rpc result) { self->End(result, nullptr); };
    return Keep(caller.Call(Request<Req>(), Items<Item>(), ended, now, StreamTime()));
  }
  /// Starts a call with a stream of requests and one reply. @param caller the caller of
  /// the method @return Ok, or why the call did not start
  template <class Item, class Rep>
  link::Status Start(const link::ClientStreamCaller<Item, Rep>& caller) {
    Flight* self = this;
    const auto ended = [self](const link::Outcome<Rep>& o) {
      self->End(o.status, &o.value);
    };
    return KeepStream<Item>(caller.Call(ended, now, StreamTime()));
  }
  /// Starts a call with streams in both directions. @param caller the caller of the
  /// method @return Ok, or why the call did not start
  template <class ReqItem, class RepItem>
  link::Status Start(const link::BidiStreamCaller<ReqItem, RepItem>& caller) {
    Flight* self = this;
    const auto ended = [self](link::Rpc result) { self->End(result, nullptr); };
    return KeepStream<ReqItem>(caller.Call(Items<RepItem>(), ended, now, StreamTime()));
  }

  /// The time of the start, on the clock that pumps the link.
  std::uint64_t now = 0;
  bool done = false;                          ///< The call has ended.
  link::Rpc status = link::Rpc::Unavailable;  ///< How it ended.
  /// Sends one item of a request stream; WouldBlock: try again later. Empty when the
  /// method has none.
  std::function<link::Status(const void* item, std::uint64_t now)> send;
  /// Ends the request stream; WouldBlock: try again later.
  std::function<link::Status(std::uint64_t now)> end;
  std::function<void()> cancel;  ///< Gives the call up.

 private:
  /// The longest time that Link takes for one call, about 34 minutes: a stream lasts that
  /// long unless --timeout says less.
  static constexpr std::chrono::milliseconds kLongest{TPP_LINK_MAX_DEADLINE_MS};

  /// The request as its own type. @return a copy of the bytes of the request
  template <class Req> Req Request() const {
    Req request;
    std::memcpy(&request, request_.data(), sizeof request);
    return request;
  }
  /// The time of a whole stream. @return --timeout when it was given, else kLongest
  std::chrono::milliseconds StreamTime() const {
    return timeout_.count() > 0 ? timeout_ : kLongest;
  }
  /// The callback for the items of a reply stream: each is printed when it comes. @return
  /// the callback
  template <class Item> auto Items() {
    Flight* self = this;
    return [self](link::Incoming<Item>& in) {
      if (in.value != nullptr) {
        self->print_(Json(self->method_.reply, in.value));
      }
    };
  }
  /// Notes how the call ended; reply is the reply, or null. @param how how it ended
  /// @param reply the reply, printed when the call is Ok
  void End(link::Rpc how, const void* reply) {
    if (how == link::Rpc::Ok && reply != nullptr) {
      print_(Json(method_.reply, reply));
    }
    status = how;
    done = true;
  }
  /// Keeps the handle of a call: without it the call is cancelled. @param made the call,
  /// or why it was not made @return Ok, or the status of made
  link::Status Keep(link::Result<link::Call> made) {
    if (!made) {
      return made.status();
    }
    auto call = std::make_shared<link::Call>(std::move(made.value()));
    cancel = [call] { (void)call->cancel(); };
    return link::Status::Ok;
  }
  /// Keeps the handle of a call that sends a stream. @param made the call, or why it was
  /// not made @return Ok, or the status of made
  template <class Item>
  link::Status KeepStream(link::Result<link::RequestStreamCall<Item>> made) {
    if (!made) {
      return made.status();
    }
    auto call = std::make_shared<link::RequestStreamCall<Item>>(std::move(made.value()));
    cancel = [call] { (void)call->cancel(); };
    end = [call](std::uint64_t at) { return call->end(at); };
    send = [call](const void* item, std::uint64_t at) {
      Item value;
      std::memcpy(&value, item, sizeof value);
      return call->send(value, at);
    };
    return link::Status::Ok;
  }

  const MethodRow& method_;                        ///< The method.
  Memory request_;                                 ///< The request.
  std::chrono::milliseconds timeout_;              ///< The time for the call, or 0.
  std::function<void(const std::string&)> print_;  ///< Takes each line.
};

}  // namespace tpp::ctl

#endif  // TPP_CTL_FLIGHT_HPP_
