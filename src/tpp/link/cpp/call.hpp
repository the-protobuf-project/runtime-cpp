/**
 * @file call.hpp
 * Call (a scoped handle of an open call), Reply<Rep> (the way to answer a served call) and Outcome<Rep> (what a caller's callback gets).
 */
#ifndef TPP_LINK_CPP_CALL_HPP_
#define TPP_LINK_CPP_CALL_HPP_

#include "tpp/link/cpp/base_dispatch.hpp"

namespace tpp::link {

/** The end of a call: the final status and, when it is Rpc::Ok, the decoded reply. A reply that does not decode is Rpc::Internal. */
template <class Rep>
struct Outcome {
  Rpc status = Rpc::Unavailable;  ///< How the call ended.
  Rep value{};                    ///< The reply; meaningful only when ok().
  /** True when the callee answered with status Ok and the reply decoded. */
  bool ok() const { return status == Rpc::Ok; }
};

/** The handle of a call in flight. Its destructor cancels the call if it has not completed; the done callback then does not run (on purpose, see cancel). Move only. */
class Call {
 public:
  /** An empty handle: nothing to cancel. */
  Call() = default;
  /** Takes over the call of o. */
  Call(Call&& o) noexcept : l_(o.l_), slot_(o.slot_), id_(o.id_) { o.l_ = nullptr; }
  /** Cancels this call, then takes over the call of o. */
  Call& operator=(Call&& o) noexcept {
    if (this != &o) {
      (void)cancel();
      l_ = o.l_, slot_ = o.slot_, id_ = o.id_, o.l_ = nullptr;
    }
    return *this;
  }
  /** Not copyable: one handle per call. */
  Call(const Call&) = delete;
  /** Not assignable by copy. */
  Call& operator=(const Call&) = delete;
  /** Cancels the call if it is still open. */
  ~Call() { (void)cancel(); }
  /** True while the call is open: issued, no result yet, not cancelled. */
  bool pending() const { return l_ != nullptr && slot_->used && slot_->call_id == id_ && slot_->owner == l_; }
  /** The call id the C core gave it. */
  std::uint32_t id() const { return id_; }
  /** Cancels at the time of the latest entry point of the link (tpp_link_cancel). NotFound when there is nothing open to cancel. */
  Status cancel() { return pending() ? cancel(l_->now_) : Status(Status::NotFound); }
  /** Cancels at time now. The callee is told with Ev::CallCancelled. In C, on_result runs inside tpp_link_cancel with CANCELLED; this class
   *  suppresses its done callback on cancel() and in the destructor, on purpose: whoever cancels already knows the call ended. */
  Status cancel(std::uint64_t now) {
    if (!pending()) return Status::NotFound;
    LinkBase* l = l_;
    l_ = nullptr;
    slot_->fn = nullptr;  // the C core runs on_result with CANCELLED inside tpp_link_cancel; the done callback is suppressed here, on purpose
    l->now_ = now;
    const Status s = Status::from_c(tpp_link_cancel(l->c_, id_, now));
    slot_->used = false;
    return s;
  }
  /** Lets go of the handle: the call stays open and its callback still runs. */
  void detach() { l_ = nullptr; }

 private:
  /** LinkBase makes the handle of a call it started. */
  friend class LinkBase;
  /** The handle of call id in slot. */
  Call(LinkBase* l, Pending* slot, std::uint32_t id) : l_(l), slot_(slot), id_(id) {}
  LinkBase* l_ = nullptr;     ///< The link; null when empty, cancelled or detached.
  Pending* slot_ = nullptr;   ///< The entry of the result awaited.
  std::uint32_t id_ = 0;      ///< The call id.
};

/** The right to answer one served call: copy it, keep it, reply later. Made by the link for each request. */
template <class Rep>
class Reply {
 public:
  /** The reply of call id on link l. */
  constexpr Reply(LinkBase* l, std::uint32_t call_id) : l_(l), id_(call_id) {}
  /** The call id. */
  constexpr std::uint32_t call_id() const { return id_; }
  /** Answers with rep (status Ok). WouldBlock: nothing was queued, the handler may return Busy so that the caller sends again. */
  Status ok(const Rep& rep) const { return l_->reply(id_, Rpc::Ok, rep); }
  /** Answers with a status other than Ok and no detail. */
  Status fail(Rpc status) const { return l_->reply(id_, status); }

 private:
  LinkBase* l_;       ///< The link.
  std::uint32_t id_;  ///< The call id.
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_CALL_HPP_
