// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/peer_link_callbacks.cc The callbacks of the link of a
 * peer: the lines it writes to the rig, and its nonces; see peer_link.h.
 * @ingroup link_tests */
#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/peer/peer_link.h"
#include "link/tests/soak/rng.h"

namespace tpp_interop {
namespace {
/// Names of the event codes 1..14 as the peer reports them (13 and 14 only from a
/// protected link, the README of this folder, "Protected peers").
const char* const kEventNames[] = {"",
                                   "OPEN",
                                   "LOST",
                                   "CAN_SEND",
                                   "NAMES_DIFFER",
                                   "SCHEMAS_DIFFER",
                                   "INCOMPATIBLE",
                                   "NO_CODEC",
                                   "NOT_OPEN",
                                   "CALL_CANCELLED",
                                   "CALL_EXPIRED",
                                   "REQUEST_END",
                                   "STREAM_FAILED",
                                   "SECURITY_REFUSED",
                                   "SECURITY_DIFFERS"};
}  // namespace

/// Writes a line to the rig, with the fault of this peer applied: the first done line
/// dropped, or the third delivery written twice.
void PeerLink::Out(const std::string& line) {
  const bool delivery =
      line.compare(0, 8, "message ") == 0 || line.compare(0, 8, "request ") == 0 ||
      line.compare(0, 5, "item ") == 0 || line.compare(0, 6, "ritem ") == 0;
  if (fault == Fault::kDropDone && line.compare(0, 5, "done ") == 0 && ++dones_ == 1U) {
    return;
  }
  emit_(ctx_, line);
  if (fault == Fault::kDupDelivery && delivery && ++deliveries_ == 3U) {
    emit_(ctx_, line);
  }
}

/// Reports a message as a "message" line. @return TPP_LINK_OK
std::int32_t PeerLink::OnMessage(void* u, const tpp_link_message* m) {
  PeerLink* p = static_cast<PeerLink*>(u);
  p->Out("message " + std::to_string(m->channel) + " " + std::to_string(m->id) + " " +
         (m->acknowledged != 0U ? "1" : "0") + " " + ToHex(m->payload, m->payload_len));
  return TPP_LINK_OK;
}

/// Reports a request as a "request" line and hands it to on_request when it is set.
/// @return TPP_LINK_OK
std::int32_t PeerLink::OnRequest(void* u, const tpp_link_request* r) {
  PeerLink* p = static_cast<PeerLink*>(u);
  p->Out("request " + std::to_string(r->call_id) + " " + std::to_string(r->channel) +
         " " + std::to_string(r->id) + " " + std::to_string(r->deadline_ms) + " " +
         ToHex(r->payload, r->payload_len));
  if (p->on_request != nullptr) {
    p->on_request(p->ctx_, r);
  }
  return TPP_LINK_OK;
}

/// Reports an event as an "event" line with its name and argument (and the second
/// argument of STREAM_FAILED), counting the losses.
void PeerLink::OnEvent(void* u, const tpp_link_event* e) {
  PeerLink* p = static_cast<PeerLink*>(u);
  if (e->code == TPP_LINK_EV_LOST) {
    ++p->lost;
  }
  const std::string name = e->code >= 1U && e->code <= 14U
                               ? kEventNames[e->code]
                               : "EV" + std::to_string(e->code);
  p->Out("event " + name + " " + std::to_string(e->arg) +
         (e->code == TPP_LINK_EV_STREAM_FAILED ? " " + std::to_string(e->arg2) : ""));
}

/// The next nonce of the link: mixed from the seed, the role and a count, never 0.
std::uint32_t PeerLink::Nonce(void* u) {
  PeerLink* p = static_cast<PeerLink*>(u);
  const std::uint32_t v = static_cast<std::uint32_t>(
      tpp_soak::Mix(p->setup_.seed ^ (static_cast<std::uint64_t>(p->setup_.role) << 40U) ^
                    ++p->nonces_));
  return v == 0U ? 1U : v;
}

/// Reports the result of a call ("result") or of an acknowledged publish ("done") and
/// forgets its tag.
void PeerLink::OnResult(void* u, const tpp_link_result* r) {
  const Ref ref = *static_cast<Ref*>(u);
  ref.self->refs_.erase(ref.tag);
  const std::string head = std::to_string(ref.tag) + " " + std::to_string(r->status);
  if (ref.call) {
    ref.self->Out("result " + head + " " + ToHex(r->payload, r->payload_len));
  } else {
    ref.self->Out("done " + head);
  }
}

}  // namespace tpp_interop
