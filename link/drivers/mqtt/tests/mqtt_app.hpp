// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/tests/mqtt_app.hpp The Link side of a node of the MQTT driver
 * tests: the configuration, the callbacks and what the application saw. Not shipped.
 * @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_MQTT_APP_HPP_
#define TPP_LINK_DRIVERS_MQTT_MQTT_APP_HPP_

#include <cstdint>
#include <vector>

#include "tpp/link.h"

namespace mqtt_test {

/// The codec id that new links of the tests give (the protobuf codec; a peer that talks
/// to another runtime sets the raw codec, 0).
inline std::uint8_t g_codec = TPP_LINK_CODEC_PROTOBUF;

/// A byte string.
using Bytes = std::vector<std::uint8_t>;

/// What one end of a link does with its messages: it counts publishes, echoes calls of id
/// 33, serves a stream of items for id 34, and keeps the results of what it asked.
class App {
 public:
  /// Fills the configuration for a link with unit packets of at most max_packet bytes;
  /// nonce is a seed that makes the nonces of the ends differ.
  explicit App(std::uint32_t max_packet = 1000, std::uint32_t nonce = 1,
               std::uint32_t ack_ms = 400)
      : nonce_(nonce * 0x1000u) {
    codec_[0] = g_codec;
    static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U,
                                              0x14BBBE7FU};
    cfg.struct_size = sizeof(cfg);
    cfg.abi_version = TPP_LINK_ABI_VERSION;
    cfg.codecs = codec_;
    cfg.codecs_len = 1;
    cfg.transport_flags =
        TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED;
    cfg.max_packet = max_packet;
    cfg.mtu = max_packet;
    cfg.max_message = 4096;
    cfg.names_count = 3;
    cfg.names_digest = kDigests[3];
    cfg.names_prefix_digests = kDigests;
    cfg.schema_digest = 0xBCA9AFE5U;
    cfg.ack_timeout_ms = ack_ms;
    cfg.user = this;
    cfg.nonce = &App::Nonce;
    cfg.on_message = &App::OnMessage;
    cfg.on_request = &App::OnRequest;
    cfg.on_event = &App::OnEvent;
    cfg.on_ritem = &App::OnRitem;
    cfg.stream_window = 4;
    cfg.tx_slots =
        2;  // the reply of a call goes out while the own call is still unacknowledged
    cfg.rx_slots =
        4;  // a call and its reply cross each other when both ends call at once
  }
  /// The link this app talks through; set by the owner after the factory.
  tpp_link* lk = nullptr;
  /// The time of the latest step, for the callbacks that reply.
  std::uint64_t now = 0;
  /// The configuration of the link.
  tpp_link_config cfg = {};
  /// True when the session is open.
  bool Open() const {
    return lk != nullptr && tpp_link_get_state(lk) == TPP_LINK_STATE_OPEN;
  }
  /// Publishes payload on channel 1, id 32, acknowledged or not; the code of
  /// tpp_link_publish.
  std::int32_t Publish(const Bytes& payload, bool ack) {
    tpp_link_publish_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = payload.data();
    a.payload_len = static_cast<std::uint32_t>(payload.size());
    a.channel = 1;
    a.id = 32;
    a.flags = ack ? TPP_LINK_PUB_ACK : 0;
    a.user = this;
    a.on_result = &App::OnPublished;
    return tpp_link_publish(lk, &a, now);
  }
  /// Calls id (33: echo, 34: a stream of ten items) on a channel (a channel carries one
  /// message at a time, so ends that call at once use different ones); the answer lands
  /// in answers and the status in call_status.
  std::int32_t Call(const Bytes& payload, std::uint32_t id = 33,
                    std::uint32_t channel = 1, std::uint32_t deadline_ms = 20000) {
    tpp_link_call_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = payload.data();
    a.payload_len = static_cast<std::uint32_t>(payload.size());
    a.channel = channel;
    a.id = id;
    a.deadline_ms = deadline_ms;
    a.user = this;
    a.on_result = &App::OnResult;
    return tpp_link_call(lk, &a, &last_call, now);
  }
  /// Called at each step: a served stream sends its items as credit allows and then
  /// replies; a caller consumes the items it got.
  void Drive() {
    while (held_call != 0 && sent_items < 10) {
      const Bytes item(20, static_cast<std::uint8_t>(sent_items));
      if (tpp_link_send_ritem(lk, held_call, item.data(),
                              static_cast<std::uint32_t>(item.size()),
                              now) != TPP_LINK_OK) {
        break;
      }
      sent_items++;
    }
    if (held_call != 0 && sent_items == 10 &&
        tpp_link_reply(lk, held_call, TPP_LINK_OK, nullptr, 0, now) == TPP_LINK_OK) {
      held_call = 0;
      sent_items = 0;
    }
    if (items.size() > consumed &&
        tpp_link_consume(lk, TPP_LINK_SIDE_CALLER, last_call,
                         static_cast<std::uint32_t>(items.size() - consumed),
                         now) == TPP_LINK_OK) {
      consumed = items.size();
    }
  }
  /// The payloads of the publishes that arrived, and how many replies and items.
  std::vector<Bytes> messages, answers, items;
  /// The statuses of the calls and of the acknowledged publishes that ended; the session
  /// events seen (TPP_LINK_EV_*).
  std::vector<std::uint32_t> call_status, pub_status, events;
  /// The call that is being served as a stream (0 for none); the items sent; the items
  /// consumed; the latest call issued; how many times the handler of id 33 ran.
  std::uint32_t held_call = 0, sent_items = 0, last_call = 0, handled = 0;
  /// The items consumed.
  std::size_t consumed = 0;

 private:
  /// A fresh non-zero nonce for each restart of the handshake.
  static std::uint32_t Nonce(void* u) {
    return ++static_cast<App*>(u)->nonce_;
  }
  /// A publish arrived: kept.
  static std::int32_t OnMessage(void* u, const tpp_link_message* m) {
    static_cast<App*>(u)->messages.emplace_back(m->payload, m->payload + m->payload_len);
    return TPP_LINK_OK;
  }
  /// A call arrived: id 34 is held for Drive, any other is answered with the same bytes.
  static std::int32_t OnRequest(void* u, const tpp_link_request* r) {
    auto* a = static_cast<App*>(u);
    if (r->id == 34) {
      a->held_call = r->call_id;
      a->sent_items = 0;
      return TPP_LINK_OK;
    }
    a->handled++;
    return tpp_link_reply(a->lk, r->call_id, TPP_LINK_OK, r->payload, r->payload_len,
                          a->now) == TPP_LINK_OK
               ? TPP_LINK_OK
               : TPP_LINK_E_BUSY;
  }
  /// An item of a reply stream arrived: kept, consumed by Drive.
  static std::int32_t OnRitem(void* u, const tpp_link_item* it) {
    static_cast<App*>(u)->items.emplace_back(it->payload, it->payload + it->payload_len);
    return TPP_LINK_OK;
  }
  /// A session event: kept.
  static void OnEvent(void* u, const tpp_link_event* e) {
    static_cast<App*>(u)->events.push_back(e->code);
  }
  /// The result of an acknowledged publish: kept.
  static void OnPublished(void* u, const tpp_link_result* r) {
    static_cast<App*>(u)->pub_status.push_back(r->status);
  }
  /// The result of a call: kept.
  static void OnResult(void* u, const tpp_link_result* r) {
    auto* a = static_cast<App*>(u);
    a->call_status.push_back(r->status);
    a->answers.emplace_back(r->payload, r->payload + r->payload_len);
  }
  /// The nonces given.
  std::uint32_t nonce_;
  /// The codec of the configuration (the configuration points at it).
  std::uint8_t codec_[1] = {0};
};

}  // namespace mqtt_test

#endif  // TPP_LINK_DRIVERS_MQTT_MQTT_APP_HPP_
