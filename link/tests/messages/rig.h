// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/messages/rig.h A rig for the message layer tests: one link with a clock, an on_message handler whose result a test sets, and one ordered log of
 * everything the application sees (messages, results, events), so that the order of spec.md sections 6.7 and 8.7 can be asserted.
 * The handshake is that of the vectors: three names, one codec, a BLE binding with 20-byte units, a peer with max_message 256. @ingroup link_tests */
#ifndef TPP_TESTS_MESSAGES_RIG_H_
#define TPP_TESTS_MESSAGES_RIG_H_

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/support/counters.h"
#include "tpp/link.h"

namespace tpp_test {

/// A byte string.
using Bytes = std::vector<std::uint8_t>;

/// The settings of a rig.
struct Opts {
  /// The codec list of this side.
  std::vector<std::uint8_t> codecs = {TPP_LINK_CODEC_PROTOBUF};
  /// The single codec the peer offers in its SETUP.
  std::uint8_t peer_codec = TPP_LINK_CODEC_PROTOBUF;
  /// False: no on_message callback is set.
  bool handler = true;
  /// Own max_message (0 = default 1024).
  std::uint32_t max_message = 0;
};

/// One message handed to on_message.
struct Got {
  /// The channel.
  std::uint32_t channel;
  /// The id.
  std::uint32_t id;
  /// 1 when the message was acknowledged.
  std::uint32_t ack;
  /// The payload.
  Bytes payload;
};

/// One link, a handler and an ordered log.
class MsgRig {
 public:
  /// Builds the link; check ok().
  explicit MsgRig(const Opts& o = Opts()) : o_(o) {
    static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U, 0x14BBBE7FU};
    cfg_.struct_size = sizeof(cfg_);
    cfg_.abi_version = TPP_LINK_ABI_VERSION;
    cfg_.codecs = o.codecs.data();
    cfg_.codecs_len = static_cast<std::uint32_t>(o.codecs.size());
    cfg_.transport_flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;
    cfg_.max_packet = 244;
    cfg_.mtu = 20;
    cfg_.max_message = o.max_message;
    cfg_.names_count = 3;
    cfg_.names_digest = kDigests[3];
    cfg_.names_prefix_digests = kDigests;
    cfg_.schema_digest = 0xBCA9AFE5U;
    cfg_.user = this;
    cfg_.nonce = &MsgRig::Nonce;
    cfg_.on_event = &MsgRig::OnEvent;
    cfg_.on_message = o.handler ? &MsgRig::OnMessage : nullptr;
    mem_.assign((tpp_link_state_size(&cfg_) + 7U) / 8U + 1U, 0U);
    init_rc_ = tpp_link_init(mem_.data(), tpp_link_state_size(&cfg_), &cfg_, &link_);
  }
  /// Releases the link.
  ~MsgRig() {
    (void)tpp_link_deinit(link_);
  }
  /// Not copyable.
  MsgRig(const MsgRig&) = delete;
  /// Not assignable.
  MsgRig& operator=(const MsgRig&) = delete;
  /// The link.
  tpp_link* l() {
    return link_;
  }
  /// True when the link was initialised.
  bool ok() const {
    return init_rc_ == TPP_LINK_OK;
  }
  /// Gives the link a unit written as hex.
  std::int32_t Rx(const std::string& hex) {
    Bytes b;
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2) {
      b.push_back(static_cast<std::uint8_t>(std::stoul(hex.substr(i, 2), nullptr, 16)));
    }
    return tpp_link_receive(l(), b.data(), static_cast<std::uint32_t>(b.size()), now);
  }
  /// The next unit as hex, "-" when nothing is to be sent now.
  std::string Tx() {
    Bytes out(600);
    std::uint32_t n = 0;
    EXPECT_EQ(tpp_link_poll_send(l(), out.data(), static_cast<std::uint32_t>(out.size()), &n, now), TPP_LINK_OK);
    std::string s;
    for (std::uint32_t i = 0; i < n; ++i) {
      s += "0123456789ABCDEF"[out[i] >> 4], s += "0123456789ABCDEF"[out[i] & 15];
    }
    return n == 0 ? "-" : s;
  }
  /// Moves the clock to t and runs the timers that are due.
  void At(std::uint64_t t) {
    now = t;
    (void)tpp_link_tick(l(), now);
  }
  /// One counter.
  std::uint32_t Count(std::uint32_t tpp_link_counters::* field) {
    tpp_link_counters c = {};
    c.struct_size = sizeof(c);
    c.abi_version = TPP_LINK_ABI_VERSION;
    EXPECT_EQ(tpp_link_get_counters(l(), &c), TPP_LINK_OK);
    return c.*field;
  }
  /// Both HELLOs: this side is ESTABLISHED with its SETUP queued.
  void Establish() {
    EXPECT_EQ(tpp_link_transport_up(l(), 0x11223344U, now), TPP_LINK_OK);
    (void)Tx();
    EXPECT_EQ(Rx("0011D4C3B2A144332211F400000104010300"), TPP_LINK_OK);
    (void)Tx();
    EXPECT_EQ(Rx("0111D4C3B2A144332211F400000104010300"), TPP_LINK_OK);
  }
  /// Establish, then the SETUPs of both sides: OPEN.
  void Open() {
    Establish();
    (void)Tx();  // my SETUP
    EXPECT_EQ(Rx(std::string("120000010603007FBEBB140204E5AFA9BC0301") + (o_.peer_codec == 1 ? "01" : "02")), TPP_LINK_OK);
    EXPECT_EQ(Tx(), "200000");
    EXPECT_EQ(Rx("200000"), TPP_LINK_OK);
    log.clear();
    got.clear();
  }
  /// A publish through the public entry point; its on_result writes to the log (only an acknowledged publish gets one).
  std::int32_t Publish(std::uint32_t channel, std::uint32_t id, const Bytes& payload, bool ack) {
    tpp_link_publish_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = payload.data();
    a.payload_len = static_cast<std::uint32_t>(payload.size());
    a.user = this;
    a.on_result = &MsgRig::OnResult;
    a.channel = channel;
    a.id = id;
    a.flags = ack ? TPP_LINK_PUB_ACK : 0U;
    return tpp_link_publish(l(), &a, now);
  }
  /// How many log entries start with prefix.
  std::uint32_t Logged(const std::string& prefix) const {
    std::uint32_t n = 0;
    for (const std::string& s : log) {
      n += s.rfind(prefix, 0) == 0 ? 1U : 0U;
    }
    return n;
  }
  /// The clock in milliseconds.
  std::uint64_t now = 1000;
  /// Everything the application saw, in order: "result STATUS", "event CODE ARG", "message ID".
  std::vector<std::string> log;
  /// The messages handed to on_message.
  std::vector<Got> got;
  /// What on_message returns.
  std::int32_t handler_result = TPP_LINK_OK;
  /// Runs inside on_message, before it returns (a test's reentrancy check).
  std::function<void(MsgRig&)> in_handler;
  /// Runs inside the on_result of an acknowledged publish, after it was logged.
  std::function<void(MsgRig&)> in_result;

 private:
  /// The nonce source.
  static std::uint32_t Nonce(void*) {
    return 0;
  }
  /// Logs an event.
  static void OnEvent(void* u, const tpp_link_event* e) {
    static_cast<MsgRig*>(u)->log.push_back("event " + std::to_string(e->code) + " " + std::to_string(e->arg));
  }
  /// Logs a result.
  static void OnResult(void* u, const tpp_link_result* r) {
    MsgRig* rig = static_cast<MsgRig*>(u);
    rig->log.push_back("result " + std::to_string(r->status) + " call " + std::to_string(r->call_id));
    if (rig->in_result) {
      rig->in_result(*rig);
    }
  }
  /// Records a message and returns handler_result.
  static std::int32_t OnMessage(void* u, const tpp_link_message* m) {
    MsgRig* r = static_cast<MsgRig*>(u);
    r->got.push_back({m->channel, m->id, m->acknowledged, Bytes(m->payload, m->payload + m->payload_len)});
    r->log.push_back("message " + std::to_string(m->id));
    if (r->in_handler) {
      r->in_handler(*r);
    }
    return r->handler_result;
  }

  /// The settings.
  Opts o_;
  /// The configuration.
  tpp_link_config cfg_ = {};
  /// The caller memory of the link.
  std::vector<std::uint64_t> mem_;
  /// The link.
  tpp_link* link_ = nullptr;
  /// The result of tpp_link_init.
  std::int32_t init_rc_ = 0;
};

}  // namespace tpp_test

#endif  // TPP_TESTS_MESSAGES_RIG_H_
