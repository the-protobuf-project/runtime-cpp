// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/stream_call.hpp
 * Incoming<T> (what a handler of a streaming call is told), RequestStreamCall<Item> (the
 * handle of a call whose request is a stream) and StreamReply<Item> (the right to answer
 * a served call with a stream of items): the typed side of spec.md section 7.7.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_STREAM_CALL_HPP_
#define TPP_LINK_CPP_STREAM_CALL_HPP_

#include "tpp/link/cpp/call.hpp"

namespace tpp::link {

/**
 * What a handler of a streaming call is told: the step, the call, and for Step::Item the
 * decoded item (for Step::Start of a method with one request, the request) in value. A
 * handler that returns Ok for an item has taken it, and the layer consumes it (spec.md
 * section 7.7, rule 2); keep() says "not yet". A served call that ends without the
 * handler's own answer is told Step::Ended with the status, once; its result is ignored.
 */
template <class T> struct Incoming {
  Step step = Step::Start;    ///< What happened.
  std::uint32_t call_id = 0;  ///< The call: the id for consume() and for a StreamReply.
  /// The decoded item or request, valid until the handler returns; null at the other
  /// steps.
  const T* value = nullptr;
  /// Step::Failed: the status of spec.md section 7.5 that ended the stream message;
  /// Step::Ended: how the call ended (Cancelled, DeadlineExceeded, Unavailable).
  Rpc status = Rpc::Ok;
  bool held = false;  ///< True once keep() was called.
  /**
   * Keeps the item: the layer does not consume it, and the application does, when it is
   * done with it, by LinkBase::consume (Side::Callee, or Side::Caller for reply items).
   * It is owed only while the call is open: after Step::Ended or an accepted reply,
   * consume answers NotFound, so drop the count there (a count that keeps it makes the
   * next call's consume InvalidArgument).
   */
  void keep() {
    held = true;
  }
};

/**
 * The handle of a call whose request is a stream: a Call (pending, id, cancel, detach,
 * and a destructor that cancels), and the sends of its items. send() returns WouldBlock
 * when there is no credit or the channel's position is held; Ev::CanSend says when to try
 * again (spec.md section 6.7). What clears it is the peer's answer (its ACK, its grant,
 * after a cancel its ACK of the CANCEL): pump the peer too between a WouldBlock and the
 * next try.
 */
template <class Item> class RequestStreamCall : public Call {
 public:
  /** An empty handle. */
  RequestStreamCall() = default;
  /** The handle of call c on link l. @param c the call @param l the link */
  RequestStreamCall(Call&& c, LinkBase* l) : Call(static_cast<Call&&>(c)), l_(l) {}
  /** Sends v as the next item at the time of the latest entry point of the link. NotFound
   * when the call is not open. @param v the item @return Status::Ok, or the error as
   * above */
  Status send(const Item& v) {
    return pending() ? send(v, l_->now_) : Status(Status::NotFound);
  }
  /** Sends v as the next item at time now. @param v the item @param now the time now, in
   * the caller's ms @return Status::Ok, or the error */
  Status send(const Item& v, std::uint64_t now) {
    if (!pending()) {
      return Status::NotFound;
    }
    const Result<std::span<const std::byte>> b = l_->encode(v);
    return b ? l_->send_item(id(), b.value(), now) : b.status();
  }
  /** Closes the request stream with an END, behind the last item. WouldBlock while the
   * REQUEST is in flight; a second end is InvalidArgument. @return Status::Ok, or the
   * error as above */
  Status end() {
    return pending() ? l_->end(id(), l_->now_) : Status(Status::NotFound);
  }
  /** Closes the request stream at time now. @param now the time now, in the caller's ms
   * @return Status::Ok, or the error */
  Status end(std::uint64_t now) {
    return pending() ? l_->end(id(), now) : Status(Status::NotFound);
  }
  /**
   * True once after a send() or end() of this call answered WouldBlock and the link can
 take more (Ev::CanSend came): the caller's side of Step::Ready, and the same
   * promise (a signal to try again, not a promise that the next send is taken: it can
 answer WouldBlock again, and ready() is then true once more after the next Ev::CanSend).
   * Reading it clears it. False when no send was refused since it was last read, and
 false for a call that is over, so there is nothing to free. A mark for each call,
   * however many sends were refused; it needs no callable and no heap (two flags in
 padding of the entry of the call, so no size changed). Ask it in the loop that pumps the
 link.
 @return true once after a send() or end() of this call answered WouldBlock and the link
 can take more (Ev::CanSend came) */
  bool ready() {
    Pending* e = entry();
    if (e == nullptr || !e->ready) {
      return false;
    }
    e->ready = false;
    return true;
  }

 private:
  LinkBase* l_ = nullptr;  ///< The link.
};

/** The right to answer one served call with a stream: send the reply items, then finish()
 * (the REPLY, status Ok, no payload) or fail(). Copy it, keep it. A send, a finish or a
 * fail that answers WouldBlock is followed by Step::Ready of the handler. */
template <class Item> class StreamReply {
 public:
  /** The right to answer call call_id of link l. @param l the link @param call_id the
   * call id */
  constexpr StreamReply(LinkBase* l, std::uint32_t call_id) : l_(l), id_(call_id) {}
  /** The call id. @return the call id */
  constexpr std::uint32_t call_id() const {
    return id_;
  }
  /**
   * Sends v as the next reply item. WouldBlock: no credit, or the channel is held; the
 handler is run with Step::Ready at the next Ev::CanSend (once for all the refusals before
 it). NotFound: the call is over (the handler
   * is told by Step::Ended when it did not end it itself, and a copy of this right that
 lives outside the handler's state learns it from NotFound too).
 @param v the item @return Status::Ok, or the error as above */
  Status send(const Item& v) const {
    const Result<std::span<const std::byte>> b = l_->encode(v);
    return b ? l_->send_ritem(id_, b.value(), l_->now_) : b.status();
  }
  /**
   * Ends the call: the REPLY with status Ok and no payload (the items sent before it
 arrive before it). WouldBlock from the core is kept and sent later when Limits::parked
 has an entry free, as Reply::ok does,
   * and the result is Ok. With no entry free the result is WouldBlock and nothing was
 kept: the handler is run with Step::Ready at the next Ev::CanSend, and finishes again
 there (the entry is the kept
   * reply of another call, which that Ev::CanSend offers first). NotFound: the call is
 over already, or its reply is kept.
 @return Status::Ok, or the error as above */
  Status finish() const {
    return answer(Rpc::Ok);
  }
  /**
   * Ends the call with a status other than Ok. Taken or refused as finish is, and a
 WouldBlock is followed by Step::Ready in the same way. Rpc::Ok is refused: nothing is
 sent and the result is
   * InvalidArgument (a failure with Ok is a finish(); the call stays open, so the handler
 can still finish it). NotFound: the call is over already, or its reply is kept.
 @param status the status of the end, not Ok @return Status::Ok, or the error as above */
  Status fail(Rpc status) const {
    return status == Rpc::Ok ? Status(Status::InvalidArgument) : answer(status);
  }
  /** As fail(status), with a short reason in the detail of the REPLY (Reply::fail).
   * InvalidArgument for Ok or a reason longer than kMaxReason. @param status the status,
   * not Ok @param reason short UTF-8 text @return Status::Ok, or the error */
  Status fail(Rpc status, std::string_view reason) const {
    if (status == Rpc::Ok || reason.size() > kMaxReason) {
      return Status::InvalidArgument;
    }
    return answer(status, std::as_bytes(std::span(reason.data(), reason.size())));
  }

 private:
  /** Answers the call with status; a WouldBlock (nothing was kept) marks the slot of the
   * call, so that Step::Ready is owed at the next Ev::CanSend, which the core's refusal
   * has asked for. @param status the status of the reply @param detail the detail of a
   * failure (its reason), or nothing @return Status::Ok, or the error of the reply */
  Status answer(Rpc status, std::span<const std::byte> detail = {}) const {
    const Status s = l_->reply_bytes(id_, status, detail);
    if (s == Status::WouldBlock) {
      l_->streams_.mark_blocked(true, id_);
    }
    return s;
  }
  LinkBase* l_;       ///< The link.
  std::uint32_t id_;  ///< The call id.
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_STREAM_CALL_HPP_
