// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/base_ready.hpp
 * What LinkBase does at Ev::CanSend for the streams (the part after the parked replies):
 * runs again the End and Failed steps that found no room, then tells the senders that
 * were refused that they can try again: Step::Ready to the handler of a served reply
 * stream, and the mark that RequestStreamCall::ready() reads for an issued call.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_READY_HPP_
#define TPP_LINK_CPP_BASE_READY_HPP_

#include "tpp/link/cpp/base_stream.hpp"

namespace tpp::link {

/** The definition of LinkBase::retry_steps (documented in base.hpp). */
inline void LinkBase::retry_steps() {
  for (std::uint32_t i = 0; i < streams_.size(); ++i) {
    StreamSlot& s = streams_.at(i);
    if (!s.used || !s.callee || s.retry == 0) {
      continue;
    }
    const Step step = s.retry == 1 ? Step::End : Step::Failed;
    const auto status = static_cast<Rpc>(s.retry_status);
    s.retry = 0;
    stream_step(s.call_id, step, status);
  }
  for (std::uint32_t i = 0; i < streams_.size(); ++i) {
    StreamSlot& s =
        streams_.at(i);  // read again at each turn: a handler may end other calls
    if (!s.used || !s.callee || !s.blocked) {
      continue;
    }
    s.blocked = false;  // one Ready for the refusals so far; a send that is refused again
                        // in the handler marks the slot again
    if (parked_.find(s.call_id) == nullptr) {
      stream_step(s.call_id, Step::Ready,
                  Rpc::Ok);  // a kept finish or fail: the call has ended for the handler
    }
  }
  for (std::uint32_t i = 0; i < b_.pend_n; ++i) {
    Pending& p = b_.pend[i];
    if (p.used && p.blocked) {
      p.blocked = false, p.ready = true;
    }
  }
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_READY_HPP_
