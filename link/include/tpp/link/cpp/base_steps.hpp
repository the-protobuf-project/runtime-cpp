// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/base_steps.hpp
 * The members of LinkBase that run the steps of a served streaming call for the events of
 * the core: the end or failure of its request stream, its end without the handler
 * (cancelled, expired, lost), which also drops its parked reply, Ev::CanSend, which
 * offers the parked replies again, and the consumes owed after receive.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_STEPS_HPP_
#define TPP_LINK_CPP_BASE_STEPS_HPP_

#include "tpp/link/cpp/base_dispatch.hpp"

namespace tpp::link {

/** The definition of LinkBase::stream_step (documented in base.hpp). */
inline void LinkBase::stream_step(std::uint32_t call_id, Step step, Rpc status) {
  const StreamSlot* s = streams_.find(true, call_id);
  const Entry* e = s != nullptr ? find(s->id) : nullptr;
  if (e == nullptr || e->kind != Kind::Stream || e->fn == nullptr) {
    return;
  }
  const HandlerFn fn = e->fn;
  const Closure data = e->data;
  const Status r = fn(*this, data,
                      In{{},
                         call_id,
                         step,
                         status,
                         nullptr});  // an event has no answer: Ok, or "not yet" (below)
  StreamSlot* again =
      r.ok()
          ? nullptr
          : streams_.find(
                true,
                call_id);  // the handler may have answered the call, which frees the slot
  if (again != nullptr && step != Step::Ready &&
      (r == Status::Busy || r == Status::WouldBlock)) {
    again->retry = step == Step::End
                       ? 1
                       : 2;  // its reply had no room: the application's send raised the
                             // flag of Ev::CanSend, and the step is run again then
    again->retry_status = static_cast<std::uint8_t>(status);
  }
}

/** The definition of LinkBase::stream_ended (documented in base.hpp). */
inline void LinkBase::stream_ended(std::uint32_t call_id, Rpc status) {
  StreamSlot* s = streams_.find(true, call_id);
  if (s == nullptr) {
    return;  // the handler answered the call (its slot went with the answer), or it never
             // started
  }
  const Entry* e = find(s->id);
  s->used = false;  // first: whatever the handler does from here finds the call over, and
                    // nothing runs the step twice
  if (e == nullptr || e->kind != Kind::Stream || e->fn == nullptr) {
    return;
  }
  const HandlerFn fn = e->fn;
  const Closure data = e->data;
  (void)fn(*this, data,
           In{{},
              call_id,
              Step::Ended,
              status,
              nullptr});  // the call is over: there is nothing to answer
}

/** The definition of LinkBase::end_served (documented in base.hpp). */
inline void LinkBase::end_served(Rpc status) {
  parked_.drop_all();  // the answers that were kept are not sent: the session is over (a
                       // handler of Step::Ended that answers meets NotFound or NotOpen)
  for (std::uint32_t i = 0; i < streams_.size(); ++i) {
    const StreamSlot& s = streams_.at(
        i);  // read again at each turn: a handler of Step::Ended may end other calls
    if (s.used && s.callee) {
      stream_ended(s.call_id, status);
    }
  }
}

/** The definition of LinkBase::stream_event (documented in base.hpp). */
inline void LinkBase::stream_event(const tpp_link_event& e) {
  switch (e.code) {
    case TPP_LINK_EV_REQUEST_END:
      stream_step(static_cast<std::uint32_t>(e.arg), Step::End, Rpc::Ok);
      break;
    case TPP_LINK_EV_STREAM_FAILED:
      stream_step(static_cast<std::uint32_t>(e.arg), Step::Failed,
                  static_cast<Rpc>(e.arg2));
      break;
    case TPP_LINK_EV_CALL_CANCELLED:
      parked_.drop(static_cast<std::uint32_t>(e.arg)),
          stream_ended(static_cast<std::uint32_t>(e.arg), Rpc::Cancelled);
      break;  // the call is gone: its parked reply is dropped, the handler is told
    case TPP_LINK_EV_CALL_EXPIRED:
      parked_.drop(static_cast<std::uint32_t>(e.arg)),
          stream_ended(static_cast<std::uint32_t>(e.arg), Rpc::DeadlineExceeded);
      break;
    case TPP_LINK_EV_LOST:
      end_served(Rpc::Unavailable);
      break;  // so is every call
    case TPP_LINK_EV_CAN_SEND:
      parked_.retry(c_, now_), retry_steps();
      break;  // the parked replies first, oldest first; then a step whose reply found no
              // room
    default:
      break;
  }
}

/** The definition of LinkEntry::flush_consumes (documented in base_entry.hpp). */
inline void LinkEntry::flush_consumes(std::uint64_t now) {
  for (std::uint32_t i = 0; i < streams_.size(); ++i) {
    StreamSlot& s = streams_.at(i);
    if (!s.used || s.taken == 0 || s.call_id == 0) {
      continue;
    }
    const std::uint32_t n = s.taken;
    s.taken = 0;  // NotFound: the call ended meanwhile, and nothing is left to grant
    (void)tpp_link_consume(c_, s.callee ? TPP_LINK_SIDE_CALLEE : TPP_LINK_SIDE_CALLER,
                           s.call_id, n, now);
  }
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_STEPS_HPP_
