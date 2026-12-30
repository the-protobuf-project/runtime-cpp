// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/calls/rig.h A rig for the tests of calls (spec.md sections 7.3 to 7.6, 14.4 and 14.5): one link with a clock, an on_request handler whose result and
 * reply a test sets, and one ordered log of everything the application sees (results, requests, events), so that the order of spec.md
 * sections 6.7 and 8.7 can be asserted. The handshake is that of the vectors: three names, one codec, a BLE binding with 20-byte units. @ingroup link_tests */
#ifndef TPP_TESTS_CALLS_RIG_H_
#define TPP_TESTS_CALLS_RIG_H_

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

/// One link, a request handler and an ordered log.
class CallRig {
 public:
  /// Builds the link with max_calls entries in each call table (0 = default 4) and units of mtu bytes; check ok().
  explicit CallRig(std::uint32_t max_calls = 0, std::uint32_t mtu = 20) {
    static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U, 0x14BBBE7FU};
    static const std::uint8_t kCodec[1] = {TPP_LINK_CODEC_PROTOBUF};
    cfg_.struct_size = sizeof(cfg_);
    cfg_.abi_version = TPP_LINK_ABI_VERSION;
    cfg_.codecs = kCodec;
    cfg_.codecs_len = 1;
    cfg_.transport_flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;
    cfg_.max_packet = 244;
    cfg_.mtu = mtu;
    cfg_.max_calls = max_calls;
    cfg_.names_count = 3;
    cfg_.names_digest = kDigests[3];
    cfg_.names_prefix_digests = kDigests;
    cfg_.schema_digest = 0xBCA9AFE5U;
    cfg_.user = this;
    cfg_.on_event = &CallRig::OnEvent;
    cfg_.on_request = &CallRig::OnRequest;
    mem_.assign((tpp_link_state_size(&cfg_) + 7U) / 8U + 1U, 0U);
    init_rc_ = tpp_link_init(mem_.data(), tpp_link_state_size(&cfg_), &cfg_, &link_);
  }
  /// Releases the link.
  ~CallRig() {
    (void)tpp_link_deinit(link_);
  }
  /// Not copyable.
  CallRig(const CallRig&) = delete;
  /// Not assignable.
  CallRig& operator=(const CallRig&) = delete;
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
  /// Both HELLOs and both SETUPs: OPEN. The log is empty afterwards.
  void Open() {
    EXPECT_EQ(tpp_link_transport_up(l(), 0x11223344U, now), TPP_LINK_OK);
    (void)Tx();
    EXPECT_EQ(Rx("0011D4C3B2A144332211F400000104010300"), TPP_LINK_OK);
    (void)Tx();
    EXPECT_EQ(Rx("0111D4C3B2A144332211F400000104010300"), TPP_LINK_OK);
    (void)Tx();  // my SETUP
    EXPECT_EQ(Rx("120000010603007FBEBB140204E5AFA9BC030101"), TPP_LINK_OK);
    EXPECT_EQ(Tx(), "200000");
    EXPECT_EQ(Rx("200000"), TPP_LINK_OK);
    log.clear();
  }
  /// Both HELLOs and the SETUPs, but my SETUP gets no final ACK: ESTABLISHED, receiving, not OPEN. The log is empty afterwards.
  void OpenUnacked() {
    EXPECT_EQ(tpp_link_transport_up(l(), 0x11223344U, now), TPP_LINK_OK);
    (void)Tx();
    EXPECT_EQ(Rx("0011D4C3B2A144332211F400000104010300"), TPP_LINK_OK);
    (void)Tx();
    EXPECT_EQ(Rx("0111D4C3B2A144332211F400000104010300"), TPP_LINK_OK);
    (void)Tx();  // my SETUP
    EXPECT_EQ(Rx("120000010603007FBEBB140204E5AFA9BC030101"), TPP_LINK_OK);
    EXPECT_EQ(Tx(), "200000");
    log.clear();
  }
  /// A call through the public entry point; its on_result writes to the log. *id is the call id.
  std::int32_t Call(std::uint32_t channel, std::uint32_t method, std::uint32_t deadline_ms, const Bytes& payload, std::uint32_t* id) {
    tpp_link_call_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = payload.data();
    a.payload_len = static_cast<std::uint32_t>(payload.size());
    a.user = this;
    a.on_result = &CallRig::OnResult;
    a.channel = channel;
    a.id = method;
    a.deadline_ms = deadline_ms;
    return tpp_link_call(l(), &a, id, now);
  }
  /// The application's cancel.
  std::int32_t Cancel(std::uint32_t id) {
    return tpp_link_cancel(l(), id, now);
  }
  /// The application's reply.
  std::int32_t Reply(std::uint32_t id, std::int32_t status, const Bytes& payload) {
    return tpp_link_reply(l(), id, status, payload.empty() ? nullptr : payload.data(), static_cast<std::uint32_t>(payload.size()), now);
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
  /// Everything the application saw, in order: "result STATUS call ID", "request CALL", "event CODE ARG".
  std::vector<std::string> log;
  /// What on_request returns.
  std::int32_t request_result = TPP_LINK_OK;
  /// Runs inside on_request (a test's reply or reentrancy check), before it returns request_result.
  std::function<void(CallRig&, const tpp_link_request&)> in_request;
  /// Runs inside every on_result, after it was logged.
  std::function<void(CallRig&, const tpp_link_result&)> in_result;
  /// Runs inside every event, after it was logged.
  std::function<void(CallRig&, const tpp_link_event&)> in_event;
  /// The payload of the last result, as hex.
  std::string result_payload;

 private:
  /// Logs an event.
  static void OnEvent(void* u, const tpp_link_event* e) {
    CallRig* rig = static_cast<CallRig*>(u);
    rig->log.push_back("event " + std::to_string(e->code) + " " + std::to_string(e->arg));
    if (rig->in_event) {
      rig->in_event(*rig, *e);
    }
  }
  /// Logs a result.
  static void OnResult(void* u, const tpp_link_result* r) {
    CallRig* rig = static_cast<CallRig*>(u);
    rig->result_payload.clear();
    for (std::uint32_t i = 0; i < r->payload_len; ++i) {
      rig->result_payload += "0123456789ABCDEF"[r->payload[i] >> 4], rig->result_payload += "0123456789ABCDEF"[r->payload[i] & 15];
    }
    rig->log.push_back("result " + std::to_string(r->status) + " call " + std::to_string(r->call_id));
    if (rig->in_result) {
      rig->in_result(*rig, *r);
    }
  }
  /// Logs a request and returns request_result.
  static std::int32_t OnRequest(void* u, const tpp_link_request* r) {
    CallRig* rig = static_cast<CallRig*>(u);
    rig->log.push_back("request " + std::to_string(r->call_id));
    if (rig->in_request) {
      rig->in_request(*rig, *r);
    }
    return rig->request_result;
  }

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

#endif  // TPP_TESTS_CALLS_RIG_H_
