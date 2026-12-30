// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/can/tests/can_node.hpp One node of the CAN driver tests: a port on a simulated bus, a link over the driver, and what the application saw. Not shipped. @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_CAN_NODE_HPP_
#define TPP_LINK_DRIVERS_CAN_CAN_NODE_HPP_

#include <cstdint>
#include <memory>
#include <vector>

#include "link/drivers/can/can.h"
#include "link/platforms/stacks/can/sim/sim.h"
#include "tpp/link.h"

namespace can_test {

/// One node: a port on the bus, a link over the driver, and what the application saw.
class Node {
 public:
  /// Builds node number idx on bus: its ports ids tx and rx, the format flags (TPP_CAN_F_*), the unit size, the BS and STmin it announces and the hand-over H (0 gives the default); a buffer
  /// short_by bytes too small is for the test of the refusal.
  Node(tpp_can_sim* bus, std::uint32_t idx, std::uint32_t tx, std::uint32_t rx, std::uint32_t flags, std::uint32_t unit = 244, std::uint32_t bs = 0,
       std::uint32_t stmin = 0, std::uint32_t hand = 1, std::uint32_t short_by = 0)
      : idx_(idx), buffer_(TPP_LINK_CAN_BUFFER_H(unit, hand != 0 && hand <= 64 ? hand : 1U) - short_by) {
    static const std::uint8_t kCodec[1] = {TPP_LINK_CODEC_PROTOBUF};
    static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U, 0x14BBBE7FU};
    tpp_can_sim_attach(bus, idx, &port_);
    cfg_.struct_size = sizeof(cfg_);
    cfg_.abi_version = TPP_LINK_ABI_VERSION;
    cfg_.codecs = kCodec;
    cfg_.codecs_len = 1;
    cfg_.transport_flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_ORDERED;
    cfg_.max_packet = unit - 4;
    cfg_.mtu = unit;
    cfg_.max_message = 8192;
    cfg_.names_count = 3;
    cfg_.names_digest = kDigests[3];
    cfg_.names_prefix_digests = kDigests;
    cfg_.schema_digest = 0xBCA9AFE5U;
    cfg_.user = this;
    cfg_.nonce = &Node::Nonce;
    cfg_.on_message = &Node::OnMessage;
    cfg_.on_request = &Node::OnRequest;
    cfg_.on_event = &Node::OnEvent;
    cfg_.on_ritem = &Node::OnRitem;
    cfg_.stream_window = 4;
    opt_.struct_size = sizeof(opt_);
    opt_.abi_version = TPP_LINK_ABI_VERSION;
    opt_.port = &port_;
    opt_.state = &state_;
    opt_.buffer = buffer_.data();
    opt_.buffer_len = static_cast<std::uint32_t>(buffer_.size());
    opt_.tx_id = tx;
    opt_.rx_id = rx;
    opt_.flags = flags;
    opt_.unit = unit;
    opt_.bs = bs;
    opt_.stmin = stmin;
    opt_.hand_over = hand;
    opt_.txdl = (flags & TPP_CAN_F_FD) != 0 ? 64 : 8;
    mem_.assign((tpp_link_conn_memory_size(&cfg_) + 7U) / 8U + 1U, 0U);
    rc = tpp_link_can_use(&conn_, &opt_, &cfg_, mem_.data(), static_cast<std::uint32_t>(mem_.size() * 8));
  }
  /// Releases the conn.
  ~Node() {
    tpp_link_conn_close(&conn_);
  }
  /// Not copyable.
  Node(const Node&) = delete;
  /// Not assignable.
  Node& operator=(const Node&) = delete;
  /// The link.
  tpp_link* link() {
    return tpp_link_conn_link(&conn_);
  }
  /// The conn.
  tpp_link_conn* conn() {
    return &conn_;
  }
  /// The counters of the binding.
  const tpp_isotp_counters& ctr() const {
    return state_.ctr;
  }
  /// True when the session is open.
  bool open() {
    return tpp_link_get_state(link()) == TPP_LINK_STATE_OPEN;
  }
  /// Publishes payload on channel 1, id 32, acknowledged or not; the code of tpp_link_publish.
  std::int32_t Publish(const std::vector<std::uint8_t>& payload, std::uint64_t now, bool ack) {
    tpp_link_publish_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = payload.data();
    a.payload_len = static_cast<std::uint32_t>(payload.size());
    a.channel = 1;
    a.id = 32;
    a.flags = ack ? TPP_LINK_PUB_ACK : 0;
    a.user = this;
    a.on_result = &Node::OnPublished;
    return tpp_link_publish(link(), &a, now);
  }
  /// Calls id 33 on channel 1 with payload; the answer lands in answers and the status in call_status.
  std::int32_t Call(const std::vector<std::uint8_t>& payload, std::uint64_t now, std::uint32_t method = 33) {
    tpp_link_call_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = payload.data();
    a.payload_len = static_cast<std::uint32_t>(payload.size());
    a.channel = 1;
    a.id = method;
    a.deadline_ms = 20000;
    a.user = this;
    a.on_result = &Node::OnResult;
    return tpp_link_call(link(), &a, &last_call, now);
  }
  /// Called by the rig at each step: a served stream sends its items as credit allows and then replies; a caller consumes the items it got.
  void Drive(std::uint64_t now) {
    while (held_call != 0 && sent_items < stream_items) {
      const std::vector<std::uint8_t> item(20, static_cast<std::uint8_t>(sent_items));
      if (tpp_link_send_ritem(link(), held_call, item.data(), static_cast<std::uint32_t>(item.size()), now) != TPP_LINK_OK) {
        break;
      }
      sent_items++;
    }
    if (held_call != 0 && sent_items == stream_items && tpp_link_reply(link(), held_call, TPP_LINK_OK, nullptr, 0, now) == TPP_LINK_OK) {
      held_call = 0;
    }
    if (items.size() > consumed &&
        tpp_link_consume(link(), TPP_LINK_SIDE_CALLER, last_call, static_cast<std::uint32_t>(items.size() - consumed), now) == TPP_LINK_OK) {
      consumed = items.size();
    }
  }
  /// The items of a reply stream that arrived; the call a server holds for its stream; the items to send and sent; the items consumed; the latest call issued.
  std::vector<std::vector<std::uint8_t>> items;
  /// The call that the server holds for its stream (0 for none).
  std::uint32_t held_call = 0;
  /// How many items the server sends before it replies, and how many it has sent.
  std::uint32_t stream_items = 10, sent_items = 0;
  /// How many items the caller has consumed.
  std::size_t consumed = 0;
  /// The call id of the latest call issued.
  std::uint32_t last_call = 0;
  /// The node runs its loop every period milliseconds only (1: every millisecond): a slow application, whose receive queue can overrun.
  std::uint32_t period = 1;
  /// The code of the factory.
  std::int32_t rc = 0;
  /// The payloads of the publishes that arrived.
  std::vector<std::vector<std::uint8_t>> messages;
  /// The payloads of the replies of calls, and their statuses.
  std::vector<std::vector<std::uint8_t>> answers;
  /// The statuses of the calls and of the acknowledged publishes that ended.
  std::vector<std::uint32_t> call_status, pub_status;
  /// The session events seen (TPP_LINK_EV_*).
  std::vector<std::uint32_t> events;

 private:
  /// A fresh non-zero nonce for each restart of the handshake.
  static std::uint32_t Nonce(void* u) {
    return 0x1000u * (static_cast<Node*>(u)->idx_ + 1) + ++static_cast<Node*>(u)->nonces_;
  }
  /// A publish arrived: kept.
  static std::int32_t OnMessage(void* u, const tpp_link_message* m) {
    static_cast<Node*>(u)->messages.emplace_back(m->payload, m->payload + m->payload_len);
    return TPP_LINK_OK;
  }
  /// A call arrived: answered with the same bytes.
  static std::int32_t OnRequest(void* u, const tpp_link_request* r) {
    if (r->id == 34) {  // the stream method: held until the rig has sent its items
      static_cast<Node*>(u)->held_call = r->call_id;
      return TPP_LINK_OK;
    }
    return tpp_link_reply(static_cast<Node*>(u)->link(), r->call_id, TPP_LINK_OK, r->payload, r->payload_len, static_cast<Node*>(u)->now_) == TPP_LINK_OK
               ? TPP_LINK_OK
               : TPP_LINK_E_BUSY;
  }
  /// An item of a reply stream arrived: kept, consumed by Drive.
  static std::int32_t OnRitem(void* u, const tpp_link_item* it) {
    static_cast<Node*>(u)->items.emplace_back(it->payload, it->payload + it->payload_len);
    return TPP_LINK_OK;
  }
  /// A session event: kept.
  static void OnEvent(void* u, const tpp_link_event* e) {
    static_cast<Node*>(u)->events.push_back(e->code);
  }
  /// The result of an acknowledged publish: kept.
  static void OnPublished(void* u, const tpp_link_result* r) {
    static_cast<Node*>(u)->pub_status.push_back(r->status);
  }
  /// The result of a call: kept.
  static void OnResult(void* u, const tpp_link_result* r) {
    auto* n = static_cast<Node*>(u);
    n->call_status.push_back(r->status);
    n->answers.emplace_back(r->payload, r->payload + r->payload_len);
  }
  /// The rig moves the clock of a node.
  friend class Rig;
  /// The number of the node on the bus; the nonces given.
  std::uint32_t idx_, nonces_ = 0;
  /// The time of the latest step.
  std::uint64_t now_ = 0;
  /// The port of the node.
  tpp_can port_ = {};
  /// The state of the driver.
  tpp_link_can_state state_ = {};
  /// The options of the driver.
  tpp_link_can_options opt_ = {};
  /// The buffer of the driver.
  std::vector<std::uint8_t> buffer_;
  /// The memory of the link.
  std::vector<std::uint64_t> mem_;
  /// The configuration of the link.
  tpp_link_config cfg_ = {};
  /// The conn.
  tpp_link_conn conn_ = {};
};

}  // namespace can_test

#endif  // TPP_LINK_DRIVERS_CAN_CAN_NODE_HPP_
