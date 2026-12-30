// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/channel/fake_messages.cc The fake message layer of the channel tests
 * (see fake_messages.h). It defines every function of messages.h, so the linker never
 * takes messages.o from the library. @ingroup link_tests */
#include "link/tests/channel/fake_messages.h"

#include <cstring>

extern "C" {
#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/session/setup.h"
}

namespace tpp_test {

/// The one fake application, made on first use.
FakeApp& App() {
  static FakeApp app;
  return app;
}

/// Forgets everything the fake application saw and was told.
void ResetApp() {
  App() = FakeApp();
}

}  // namespace tpp_test

extern "C" {

/// The RPC status of an ACK status: 0 for 0, RESOURCE_EXHAUSTED for BUSY, INTERNAL
/// otherwise.
int32_t tpp_link_msg_status(uint32_t ack_status, uint32_t* rpc) {
  *rpc = ack_status == 0
             ? 0
             : (ack_status == TPP_LINK_AS_BUSY ? TPP_LINK_STATUS_RESOURCE_EXHAUSTED
                                               : TPP_LINK_STATUS_INTERNAL);
  return TPP_LINK_OK;
}

/// The admission of messages.h, played by the test: the status the test set, or
/// UNKNOWN_ID for a publish or request of an id that is not in the table.
// NOLINTNEXTLINE(misc-const-correctness): the signature of messages.h
int32_t tpp_link_msg_admit(tpp_link* l, const tpp_link_pkt*, tpp_link_msg_head* h,
                           std::uint32_t* status) {
  *status = tpp_test::App().admit_status;
  if (*status == 0 &&
      (h->kind == TPP_LINK_KIND_PUBLISH || h->kind == TPP_LINK_KIND_REQUEST) &&
      tpp_link_names_check(l, h->id) != TPP_LINK_OK) {
    *status = TPP_LINK_AS_UNKNOWN_ID;
  }
  return TPP_LINK_OK;
}

/// Keeps the message in delivered and answers with the status the test set, or with the
/// application's own answer to a publish.
int32_t tpp_link_msg_deliver(tpp_link* l, const tpp_link_rx_msg* m,
                             std::uint32_t* status) {
  tpp_test::Delivered d;
  d.channel = m->channel;
  d.kind = m->head.kind;
  d.id = m->head.id;
  d.ackreq = m->ackreq;
  d.payload.assign(m->payload, m->payload + m->payload_len);
  tpp_test::App().delivered.push_back(d);
  *status = tpp_test::App().deliver_status;
  if (m->head.kind == TPP_LINK_KIND_PUBLISH &&
      l->kept.on_message != nullptr) {  // the application's own answer
    tpp_link_message msg = {};
    int32_t result = 0;
    msg.payload = m->payload;
    msg.payload_len = m->payload_len;
    msg.channel = m->channel;
    msg.id = m->head.id;
    msg.acknowledged = m->ackreq;
    (void)tpp_link_ev_message(l, &msg, &result);
    *status = result == 0 ? *status
                          : (result == TPP_LINK_E_BUSY
                                 ? 1
                                 : (result == TPP_LINK_E_NO_HANDLER
                                        ? 6
                                        : (result == TPP_LINK_E_UNKNOWN_ID ? 3 : 7)));
  }
  return TPP_LINK_OK;
}

/// Checks a publish as the real messages layer does (open, known id, size, codec) and
/// queues it on its channel.
int32_t tpp_link_msg_publish(tpp_link* l, const tpp_link_publish_args* a) {
  tpp_link_tx_req r = {};
  std::uint32_t slot = 0;
  if (l->session.state != TPP_LINK_STATE_OPEN) {
    return TPP_LINK_E_NOT_OPEN;
  }
  if (tpp_link_names_check(l, a->id) != TPP_LINK_OK) {
    return TPP_LINK_E_UNKNOWN_ID;
  }
  if (a->payload_len > l->kept.max_message ||
      (l->session.peer_max_message != 0 &&
       a->payload_len > l->session.peer_max_message)) {
    return TPP_LINK_E_TOO_LARGE;
  }
  if (tpp_link_codec_check(l, a->payload_len) != TPP_LINK_OK) {
    return TPP_LINK_E_NO_CODEC;
  }
  r.payload = a->payload;
  r.payload_len = a->payload_len;
  r.user = a->user;
  r.on_result = a->on_result;
  r.id = static_cast<std::uint16_t>(a->id);
  r.channel = static_cast<std::uint8_t>(a->channel);
  r.kind = TPP_LINK_KIND_PUBLISH;
  r.ackreq = (a->flags & TPP_LINK_PUB_ACK) != 0 ? 1 : 0;
  return tpp_link_chtx_queue(l, &r, &slot);
}

/// Keeps the end of a send in ended and gives its result to the application.
int32_t tpp_link_msg_tx_done(tpp_link* l, const tpp_link_tx_done* d) {
  std::uint32_t rpc = 0;
  tpp_test::App().ended.push_back({d->channel, d->id, d->status});
  (void)tpp_link_msg_status(d->status, &rpc);
  return tpp_link_ev_result(l, d->on_result, d->user, 0, rpc, nullptr, 0);
}

/// Gives UNAVAILABLE to the application for every failed send slot, and frees it.
int32_t tpp_link_msg_fail_all(tpp_link* l) {
  for (std::uint32_t i = 1; i <= l->kept.tx_slots; ++i) {
    tpp_link_tx_slot* s = tpp_link_txs(l, i);
    if (s->state == TPP_LINK_TS_FAILED) {
      const tpp_link_tx_slot t = *s;
      std::memset(s, 0, sizeof *s);
      (void)tpp_link_ev_result(l, t.on_result, t.user, 0, TPP_LINK_STATUS_UNAVAILABLE,
                               nullptr, 0);
    }
  }
  return TPP_LINK_OK;
}

}  // extern "C"
