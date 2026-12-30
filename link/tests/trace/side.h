// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/trace/side.h One side of the trace rig (rig.h): a real link of the C
 * core with a trace hook, and handlers that take everything. @ingroup link_tests */
#ifndef TPP_TESTS_TRACE_SIDE_H_
#define TPP_TESTS_TRACE_SIDE_H_

#include <cstdint>
#include <vector>

#include "link/tests/trace/log.h"
#include "tpp/link.h"

namespace tpp_test {

/// What a side does with a request: keeps it for a later Reply, or replies inside the
/// handler.
enum class Serve {
  kLater,
  kInside
};

/// One side: a link with a hook, and handlers that take everything.
class Side {
 public:
  /// A side with the given mask (hook on when traced), ack timeout and retries (0 =
  /// default), call entries and stream window; its nonce is nonce. Check ok().
  Side(char name, std::uint32_t mask, bool traced, std::uint32_t ack_ms,
       std::uint32_t retries, std::uint32_t window)
      : name_(name) {
    static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U,
                                              0x14BBBE7FU};
    static const std::uint8_t kCodec[1] = {TPP_LINK_CODEC_PROTOBUF};
    cfg_.struct_size = sizeof(cfg_);
    cfg_.abi_version = TPP_LINK_ABI_VERSION;
    cfg_.codecs = kCodec;
    cfg_.codecs_len = 1;
    cfg_.transport_flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY |
                           TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;
    cfg_.max_packet = 244;
    cfg_.mtu = 20;
    cfg_.names_count = 3;
    cfg_.names_digest = kDigests[3];
    cfg_.names_prefix_digests = kDigests;
    cfg_.schema_digest = 0xBCA9AFE5U;
    cfg_.ack_timeout_ms = ack_ms;
    cfg_.retries = retries;
    cfg_.stream_window = window;
    cfg_.user = this;
    cfg_.on_request = &Side::OnRequest;
    cfg_.on_message = &Side::OnMessage;
    cfg_.on_item = &Side::OnItem;
    cfg_.on_ritem = &Side::OnItem;
    if (traced) {
      cfg_.on_trace = &Log::Hook;
      cfg_.trace_user = &log;
      cfg_.trace_mask = mask;
    }
    mem_.assign((tpp_link_state_size(&cfg_) + 7U) / 8U + 1U, 0U);
    rc_ = tpp_link_init(mem_.data(), tpp_link_state_size(&cfg_), &cfg_, &link_);
  }
  /// Releases the link.
  ~Side() {
    (void)tpp_link_deinit(link_);
  }
  Side(const Side&) = delete;             ///< Not copyable.
  Side& operator=(const Side&) = delete;  ///< Not assignable.
  /// The link.
  tpp_link* l() {
    return link_;
  }
  /// True when the link was initialised.
  bool ok() const {
    return rc_ == TPP_LINK_OK;
  }
  /// The letter of the side.
  char name() const {
    return name_;
  }
  /// A call of method id on channel with a two byte body; *call_id is the call. The
  /// result status goes to results.
  std::int32_t Call(std::uint32_t channel, std::uint32_t id, std::uint32_t deadline_ms,
                    std::uint64_t at, std::uint32_t* call_id) {
    tpp_link_call_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = body.data();
    a.payload_len = static_cast<std::uint32_t>(body.size());
    a.user = this;
    a.on_result = &Side::OnResult;
    a.channel = channel;
    a.id = id;
    a.deadline_ms = deadline_ms;
    return tpp_link_call(link_, &a, call_id, at);
  }
  /// A publish of id on channel with a two byte body, acknowledged or not.
  std::int32_t Publish(std::uint32_t channel, std::uint32_t id, bool ack,
                       std::uint64_t at) {
    tpp_link_publish_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = body.data();
    a.payload_len = static_cast<std::uint32_t>(body.size());
    a.user = this;
    a.on_result = &Side::OnResult;
    a.channel = channel;
    a.id = id;
    a.flags = ack ? TPP_LINK_PUB_ACK : 0U;
    return tpp_link_publish(link_, &a, at);
  }
  /// A reply to the call id.
  std::int32_t Reply(std::uint32_t call_id, std::uint64_t at) {
    return tpp_link_reply(link_, call_id, 0, body.data(),
                          static_cast<std::uint32_t>(body.size()), at);
  }
  /// The payload of every call, publish and reply.
  std::vector<std::uint8_t> body{8, 1};
  Log log;                            ///< What the hook saw.
  std::uint64_t now = 0;              ///< The time the handlers reply at.
  Serve serve = Serve::kLater;        ///< What the request handler does.
  std::vector<std::uint32_t> served;  ///< The call ids of the requests that arrived.
  /// The status of every call or publish that ended.
  std::vector<std::uint32_t> results;

 private:
  /// Records the status of a call or publish that ended.
  static void OnResult(void* u, const tpp_link_result* r) {
    static_cast<Side*>(u)->results.push_back(r->status);
  }
  /// Takes every publish.
  static std::int32_t OnMessage(void*, const tpp_link_message*) {
    return TPP_LINK_OK;
  }
  /// Takes every item.
  static std::int32_t OnItem(void*, const tpp_link_item*) {
    return TPP_LINK_OK;
  }
  /// Keeps the call id of the request and, when serve says so, replies inside the
  /// handler.
  static std::int32_t OnRequest(void* u, const tpp_link_request* r) {
    Side* s = static_cast<Side*>(u);
    s->served.push_back(r->call_id);
    if (s->serve == Serve::kInside) {
      (void)s->Reply(r->call_id, s->now);
    }
    return TPP_LINK_OK;
  }
  char name_;                       ///< The letter of the side.
  tpp_link_config cfg_ = {};        ///< Its configuration.
  std::vector<std::uint64_t> mem_;  ///< The memory of the link.
  tpp_link* link_ = nullptr;        ///< The link.
  std::int32_t rc_ = 0;             ///< The result of tpp_link_init.
};

}  // namespace tpp_test

#endif  // TPP_TESTS_TRACE_SIDE_H_
