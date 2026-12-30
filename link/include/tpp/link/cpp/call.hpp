// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/call.hpp
 * Call (a scoped handle of an open call), Reply<Rep> (the way to answer a served call)
 * and Outcome<Rep> (what a caller's callback gets).
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_CALL_HPP_
#define TPP_LINK_CPP_CALL_HPP_

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

#include "tpp/link/cpp/base_dispatch.hpp"

namespace tpp::link {

/** The end of a call: the final status and, when it is Rpc::Ok, the decoded reply. A
 * reply that does not decode is Rpc::Internal. */
template <class Rep> struct Outcome {
  Rpc status = Rpc::Unavailable;  ///< How the call ended.
  Rep value{};                    ///< The reply; meaningful only when ok().
  /// The bytes of reason(), held here: no heap.
  std::array<char, kMaxReason> reason_text{};
  std::uint8_t reason_size = 0;  ///< The length of reason().
  /** The callee's short reason, when it failed the call with one (Reply::fail); empty
   * otherwise, and when the detail was longer than kMaxReason. @return the reason, UTF-8
   */
  std::string_view reason() const {
    return {reason_text.data(), reason_size};
  }
  /** True when the callee answered with status Ok and the reply decoded. @return true
   * when the callee answered with status Ok and the reply decoded */
  bool ok() const {
    return status == Rpc::Ok;
  }
};

/**
 * The handle of a call in flight. An explicit cancel() ends the call as in C: the done
 * callback runs inside it with Rpc::Cancelled. Its destructor cancels the call too if it
 * has not completed, but the done callback does not run (on purpose: what it captured may
 * be gone). Move only.
 */
class Call {
 public:
  /** An empty handle: nothing to cancel. */
  Call() = default;
  /** Takes over the call of o. @param o the call to take over */
  Call(Call&& o) noexcept : l_(o.l_), slot_(o.slot_), id_(o.id_) {
    o.l_ = nullptr;
  }
  /** Cancels this call as the destructor does (no done callback), then takes over the
   * call of o. @param o the call to take over @return this handle */
  Call& operator=(Call&& o) noexcept {
    if (this != &o) {
      (void)end(false);
      l_ = o.l_, slot_ = o.slot_, id_ = o.id_, o.l_ = nullptr;
    }
    return *this;
  }
  /** Not copyable: one handle per call. */
  Call(const Call&) = delete;
  /** Not assignable by copy. */
  Call& operator=(const Call&) = delete;
  /** Cancels the call if it is still open; its done callback does not run. */
  ~Call() {
    (void)end(false);
  }
  /** True while the call is open: issued, no result yet, not cancelled. @return true
   * while the call is open */
  bool pending() const {
    return l_ != nullptr && slot_->used && slot_->call_id == id_ && slot_->owner == l_;
  }
  /** The call id the C core gave it. @return the call id the C core gave it */
  std::uint32_t id() const {
    return id_;
  }
  /** Cancels at the time of the latest entry point of the link (tpp_link_cancel); the
   * done callback runs inside with Rpc::Cancelled. NotFound when there is nothing open to
   * cancel. @return Status::Ok, or the error as above */
  Status cancel() {
    return pending() ? cancel(l_->now_) : Status(Status::NotFound);
  }
  /** Cancels at time now, as in C: the done callback runs inside this call with
   * Rpc::Cancelled, and the callee is told with Ev::CallCancelled. NotFound when there is
   * nothing open to cancel. @param now the time now, in the caller's ms @return
   * Status::Ok, or the error as above */
  Status cancel(std::uint64_t now) {
    return pending() ? end(true, now) : Status(Status::NotFound);
  }
  /** Lets go of the handle: the call stays open and its callback still runs. */
  void detach() {
    l_ = nullptr;
  }

 protected:
  /** The entry of the result awaited while the call is open, else null
   * (RequestStreamCall::ready reads its marks). @return the entry of the result awaited
   * while the call is open, else null (RequestStreamCall::ready reads its marks) */
  Pending* entry() const {
    return pending() ? slot_ : nullptr;
  }

 private:
  /** LinkBase makes the handle of a call it started. */
  friend class LinkBase;
  /** The handle of call id in slot. @param l the link @param slot the Pending entry of
   * the call @param id the call id */
  Call(LinkBase* l, Pending* slot, std::uint32_t id) : l_(l), slot_(slot), id_(id) {}
  /** Ends an open call with tpp_link_cancel at the time of the link's latest entry point;
   * the destructor and move assignment use it. @param report false to drop the done
   * callback first @return the result of tpp_link_cancel, or Status::NotFound when the
   * call is not open */
  Status end(bool report) {
    return l_ != nullptr && pending() ? end(report, l_->now_) : Status(Status::NotFound);
  }
  /** Ends the open call at time now. With report false the done callback is dropped
   * first, so the C core's on_result finds none to run. @param report false to drop the
   * done callback first @param now the time now, in the caller's ms @return the result of
   * tpp_link_cancel */
  Status end(bool report, std::uint64_t now) {
    LinkBase* l = l_;
    l_ = nullptr;
    if (!report) {
      slot_->fn = nullptr;
    }
    l->now_ = now;
    const Status s = Status::from_c(tpp_link_cancel(l->c_, id_, now));
    if (slot_->used && slot_->call_id == id_) {
      slot_->used =
          false;  // the entry may already serve a call that the done callback started
    }
    return s;
  }
  LinkBase* l_ = nullptr;    ///< The link; null when empty, cancelled or detached.
  Pending* slot_ = nullptr;  ///< The entry of the result awaited.
  std::uint32_t id_ = 0;     ///< The call id.
};

/** The right to answer one served call: copy it, keep it, reply later. Made by the link
 * for each request. */
template <class Rep> class Reply {
 public:
  /** The reply of call id on link l. @param l the link @param call_id the call id */
  constexpr Reply(LinkBase* l, std::uint32_t call_id) : l_(l), id_(call_id) {}
  /** The call id. @return the call id */
  constexpr std::uint32_t call_id() const {
    return id_;
  }
  /**
   * Answers with rep (status Ok). The core refuses a reply with WouldBlock while the
 channel's position holds this side's own acknowledged message (spec.md
   * 6.7: its own REQUEST, until the final ACK). Then, with an entry free (Limits::parked,
 1 by default), the layer keeps the encoded reply and returns Ok:
   * "taken; it is sent at the next Ev::CanSend, oldest first on its channel, unless the
 call ends first" (cancelled, deadline passed or session lost: it is dropped,
   * never sent, and no Step::Ended follows for a call the handler answered; the same when
 the handler returns an error after it). The handler returns Ok and keeps nothing.
 WouldBlock: no entry is free, or Limits::parked
   * is 0, and nothing was queued: return Busy so that the caller sends again, or keep the
 Reply and ask again later. NotFound: answered already, or its reply is kept.
 @param rep the reply message @return Status::Ok, or the error as above */
  Status ok(const Rep& rep) const {
    return l_->reply(id_, Rpc::Ok, rep);
  }
  /**
   * Answers with a status other than Ok and no detail. Taken or refused as ok is. Rpc::Ok
 is refused: nothing is sent and the result is InvalidArgument, because a
   * failure with Ok would be an answer with no payload (the REPLY of a success is
 ok(rep), and of a stream finish()). The call stays open, so the handler can still answer
 it.
 @param status the status of the answer, not Ok @return Status::Ok, or the error as above
 */
  Status fail(Rpc status) const {
    return status == Rpc::Ok ? Status(Status::InvalidArgument) : l_->reply(id_, status);
  }
  /** As fail(status), with a short reason that the caller reads in Outcome::reason (the
   detail of the REPLY). InvalidArgument for Ok or a reason longer than kMaxReason.
   @param status the status of the answer, not Ok @param reason short UTF-8 text @return
   Status::Ok, or the error as above */
  Status fail(Rpc status, std::string_view reason) const {
    if (status == Rpc::Ok || reason.size() > kMaxReason) {
      return Status::InvalidArgument;
    }
    return l_->reply_bytes(id_, status,
                           std::as_bytes(std::span(reason.data(), reason.size())));
  }

 private:
  LinkBase* l_;       ///< The link.
  std::uint32_t id_;  ///< The call id.
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_CALL_HPP_
