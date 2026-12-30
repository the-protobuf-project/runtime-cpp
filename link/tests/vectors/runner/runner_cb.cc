// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/runner_cb.cc runner_cb.cc: the callbacks of the link
 * under test. Each records what it was given (copied, never kept by pointer).
 * @ingroup link_tests */
#include "link/tests/vectors/runner/runner.h"

namespace linkvec {
namespace {

// A struct from the core must at least cover the fields read here; otherwise the callback
// is ignored and the case fails.
template <typename T> bool Covers(const T* p, std::uint32_t struct_size) {
  return p != nullptr && struct_size >= sizeof(T);
}

}  // namespace

/// The on_message handler: records the message and returns the result set by
/// "on_message".
std::int32_t Runner::OnMessage(const tpp_link_message* m) {
  if (!Covers(m, m != nullptr ? m->struct_size : 0u)) {
    Fail("on_message: NULL or too small tpp_link_message");
    return TPP_LINK_OK;
  }
  Record r;
  r.kind = Record::Kind::kMessage;
  r.channel = m->channel;
  r.id = m->id;
  r.ack = m->acknowledged;
  if (CopyPayload(m->payload, m->payload_len, "on_message", &r.payload)) {
    records_.push_back(r);
  }
  return message_result_;
}

/// The on_request handler: records the request, replies inside the handler when asked and
/// returns the set result.
std::int32_t Runner::OnRequest(const tpp_link_request* q) {
  if (!Covers(q, q != nullptr ? q->struct_size : 0u)) {
    Fail("on_request: NULL or too small tpp_link_request");
    return TPP_LINK_OK;
  }
  Record r;
  r.kind = Record::Kind::kRequest;
  r.channel = q->channel;
  r.id = q->id;
  r.call = q->call_id;
  r.deadline = q->deadline_ms;
  if (!CopyPayload(q->payload, q->payload_len, "on_request", &r.payload)) {
    return TPP_LINK_OK;
  }
  records_.push_back(r);
  if (reply_inside_) {
    const std::uint8_t none = 0;
    const std::int32_t rc =
        tpp_link_reply(link_, q->call_id, reply_status_,
                       reply_payload_.empty() ? &none : reply_payload_.data(),
                       static_cast<std::uint32_t>(reply_payload_.size()), now_);
    Expect(rc, TPP_LINK_OK,
           "tpp_link_reply inside on_request (the reply must be accepted)");
  }
  return request_result_;
}

/// The on_result callback of publish, call and ping: records the result.
void Runner::OnResult(const tpp_link_result* p) {
  if (!Covers(p, p != nullptr ? p->struct_size : 0u)) {
    Fail("on_result: NULL or too small tpp_link_result");
    return;
  }
  Record r;
  r.kind = Record::Kind::kResult;
  r.call = p->call_id;
  r.status = p->status;
  if (CopyPayload(p->payload, p->payload_len, "on_result", &r.payload)) {
    records_.push_back(r);
  }
}

/// The on_event handler: records the event unless the case ignores it.
void Runner::OnEvent(const tpp_link_event* e) {
  if (!Covers(e, e != nullptr ? e->struct_size : 0u)) {
    Fail("on_event: NULL or too small tpp_link_event");
    return;
  }
  if (ignored_.count(e->code) != 0) {
    return;
  }
  Record r;
  r.kind = Record::Kind::kEvent;
  r.code = e->code;
  r.arg = e->arg;
  r.arg2 = e->arg2;
  records_.push_back(r);
}

/// The item handler (on_item at the callee, on_ritem at the caller): records the item and
/// returns the result set by "on_item".
std::int32_t Runner::OnItem(const tpp_link_item* it, bool at_callee) {
  if (!Covers(it, it != nullptr ? it->struct_size : 0u)) {
    Fail("on_item: NULL or too small tpp_link_item");
    return TPP_LINK_OK;
  }
  Record r;
  r.kind = at_callee ? Record::Kind::kItem : Record::Kind::kRitem;
  r.channel = it->channel;
  r.call = it->call_id;
  if (CopyPayload(it->payload, it->payload_len, "on_item", &r.payload)) {
    records_.push_back(r);
  }
  return item_result_;
}

/// The nonce source: the next value of the queue; an empty queue fails the case and
/// returns 1.
std::uint32_t Runner::OnNonce() {
  if (nonces_.empty()) {
    Fail("the core asked the nonce source, but the queue ('nonce' steps) is empty");
    return 1;
  }
  const std::uint32_t n = nonces_.front();
  nonces_.pop_front();
  return n;
}

}  // namespace linkvec
