// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/app.h What the application of one of two links does:
 * counts what it sees, keeps the messages, answers the calls (the reply is the request
 * reversed). @ingroup link_bluetooth */
#ifndef TPP_LINK_BLUETOOTH_TEST_APP_H_
#define TPP_LINK_BLUETOOTH_TEST_APP_H_

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/bluetooth/test/fake.h"
#include "tpp/link.h"

namespace bttest {

/// The byte string of the fake.
using btfake::Bytes;

/// What a link's application sees: the publishes it received, the calls it answers (the
/// reply is the request reversed), its events, its nonces.
struct App {
  /// What the application of the link was handed: the messages it received.
  std::vector<Bytes> messages;
  /// The causes of the sessions it lost, in order.
  std::vector<int> lost;
  /// The replies it owes (call id, payload); Answer sends them outside the callback.
  std::vector<std::pair<std::uint32_t, Bytes>> pending;
  /// Counts of the events OPEN and CAN_SEND and of the nonces asked.
  int opens = 0, nonces = 0, can_send = 0;
  /// The next nonce.
  std::uint32_t first = 1000;
  /// The time of the latest step.
  std::uint64_t now = 0;
  /// The link.
  tpp_link* link = nullptr;

  /// Counts a publish that arrived and keeps its payload.
  static std::int32_t OnMessage(void* u, const tpp_link_message* m) {
    static_cast<App*>(u)->messages.emplace_back(m->payload, m->payload + m->payload_len);
    return TPP_LINK_OK;
  }
  /// Keeps a call that arrived; the reply is its payload reversed.
  static std::int32_t OnRequest(void* u, const tpp_link_request* r) {
    // a reply is not made inside the callback: it waits for Answer
    Bytes back(r->payload, r->payload + r->payload_len);
    std::reverse(back.begin(), back.end());
    static_cast<App*>(u)->pending.emplace_back(r->call_id, back);
    return TPP_LINK_OK;
  }
  /// Replies the link could not take yet (WOULD_BLOCK: no slot free) are offered again at
  /// the next pass.
  void Answer() {
    for (auto it = pending.begin(); it != pending.end();) {
      const std::int32_t rc =
          tpp_link_reply(link, it->first, 0, it->second.data(),
                         static_cast<std::uint32_t>(it->second.size()), now);
      if (rc == TPP_LINK_E_WOULD_BLOCK) {
        break;
      }
      if (rc != TPP_LINK_OK) {
        ADD_FAILURE() << "reply " << it->first << " rc=" << rc;
      }
      it = pending.erase(it);
    }
  }
  /// Counts the events it needs and keeps the cause of a loss.
  static void OnEvent(void* u, const tpp_link_event* e) {
    App* a = static_cast<App*>(u);
    a->opens += e->code == TPP_LINK_EV_OPEN ? 1 : 0;
    a->can_send += e->code == TPP_LINK_EV_CAN_SEND ? 1 : 0;
    if (e->code == TPP_LINK_EV_LOST) {
      a->lost.push_back(e->arg);
    }
  }
  /// The nonce source: counts and gives the next one.
  static std::uint32_t Nonce(void* u) {
    App* a = static_cast<App*>(u);
    a->nonces++;
    return a->first++;
  }
  /// The three names of the test vectors, one codec, units of 20 at the start, packets of
  /// up to 244.
  void Fill(tpp_link_config& c, std::uint32_t nonce_start) {
    static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U,
                                              0x14BBBE7FU};
    first = nonce_start;
    c.names_count = 3;
    c.names_digest = kDigests[3];
    c.names_prefix_digests = kDigests;
    c.schema_digest = 0xBCA9AFE5U;
    c.user = this;
    c.on_message = OnMessage;
    c.on_request = OnRequest;
    c.on_event = OnEvent;
    c.nonce = Nonce;
  }
  /// True while the session of the link is open.
  bool Open() const {
    return link != nullptr && tpp_link_get_state(link) == TPP_LINK_STATE_OPEN;
  }
  /// A publish, acknowledged or not; *status is -1 until the result came.
  std::int32_t Publish(std::uint32_t channel, std::uint32_t id, const Bytes& p, bool ack,
                       int* status) {
    tpp_link_publish_args a = {TPP_LINK_HEAD(tpp_link_publish_args),
                               .payload = p.data(),
                               .user = status,
                               .on_result = Done,
                               .channel = channel,
                               .id = id,
                               .flags = ack ? TPP_LINK_PUB_ACK : 0U,
                               .payload_len = static_cast<std::uint32_t>(p.size())};
    return tpp_link_publish(link, &a, now);
  }
  /// A call with a deadline of 20 s; *status is -1 until the result came, *reply is its
  /// payload.
  std::int32_t Call(std::uint32_t channel, std::uint32_t id, const Bytes& p, int* status,
                    Bytes* reply) {
    out_ = {status, reply};
    tpp_link_call_args a = {TPP_LINK_HEAD(tpp_link_call_args),
                            .payload = p.data(),
                            .user = &out_,
                            .on_result = Result,
                            .channel = channel,
                            .id = id,
                            .deadline_ms = 20000,
                            .payload_len = static_cast<std::uint32_t>(p.size())};
    std::uint32_t call = 0;
    return tpp_link_call(link, &a, &call, now);
  }

 private:
  /// Where the result of a call goes.
  struct Out {
    int* status;   ///< Receives the status of the call.
    Bytes* reply;  ///< Receives the bytes of the reply.
  };
  /// The result of the call under way.
  Out out_ = {};
  /// The end of an acknowledged publish: the status.
  static void Done(void* u, const tpp_link_result* r) {
    *static_cast<int*>(u) = static_cast<int>(r->status);
  }
  /// The end of a call: the status and the reply.
  static void Result(void* u, const tpp_link_result* r) {
    Out* o = static_cast<Out*>(u);
    *o->status = static_cast<int>(r->status);
    if (r->payload != nullptr) {
      o->reply->assign(r->payload, r->payload + r->payload_len);
    }
  }
};

}  // namespace bttest

#endif  // TPP_LINK_BLUETOOTH_TEST_APP_H_
