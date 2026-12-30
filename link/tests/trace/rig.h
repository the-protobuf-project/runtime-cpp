// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/trace/rig.h Two real links of the C core with a trace hook each, joined by a wire in memory (docs/tracing-events.md section 3). The wire moves each unit at once, records it
 * and drops the units a test names. What a hook saw is in log.h. @ingroup link_tests */
#ifndef TPP_TESTS_TRACE_RIG_H_
#define TPP_TESTS_TRACE_RIG_H_

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "link/tests/trace/log.h"
#include "tpp/link.h"

namespace tpp_test {

/// What a side does with a request: keeps it for a later Reply, or replies inside the handler.
enum class Serve {
  kLater,
  kInside
};

/// One side: a link with a hook, and handlers that take everything.
class Side {
 public:
  /// A side with the given mask (hook on when traced), ack timeout and retries (0 = default), call entries and stream window; its nonce is nonce. Check ok().
  Side(char name, std::uint32_t mask, bool traced, std::uint32_t ack_ms, std::uint32_t retries, std::uint32_t window) : name_(name) {
    static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U, 0x14BBBE7FU};
    static const std::uint8_t kCodec[1] = {TPP_LINK_CODEC_PROTOBUF};
    cfg_.struct_size = sizeof(cfg_);
    cfg_.abi_version = TPP_LINK_ABI_VERSION;
    cfg_.codecs = kCodec;
    cfg_.codecs_len = 1;
    cfg_.transport_flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;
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
  /// A call of method id on channel with a two byte body; *call_id is the call. The result status goes to results.
  std::int32_t Call(std::uint32_t channel, std::uint32_t id, std::uint32_t deadline_ms, std::uint64_t at, std::uint32_t* call_id) {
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
  std::int32_t Publish(std::uint32_t channel, std::uint32_t id, bool ack, std::uint64_t at) {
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
    return tpp_link_reply(link_, call_id, 0, body.data(), static_cast<std::uint32_t>(body.size()), at);
  }
  std::vector<std::uint8_t> body{8, 1};  ///< The payload of every call, publish and reply.
  Log log;                               ///< What the hook saw.
  std::uint64_t now = 0;                 ///< The time the handlers reply at.
  Serve serve = Serve::kLater;           ///< What the request handler does.
  std::vector<std::uint32_t> served;     ///< The call ids of the requests that arrived.
  std::vector<std::uint32_t> results;    ///< The status of every call or publish that ended.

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
  /// Keeps the call id of the request and, when serve says so, replies inside the handler.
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

/// The two sides joined by the wire. drop(from, n) is true for the unit that side from sends as the n-th unit of the whole wire (counted from 1 after Open()).
class Pair {
 public:
  /// Two sides; traced false builds them with no hook.
  explicit Pair(std::uint32_t mask = TPP_LINK_TRACE_DEFAULT, bool traced = true, std::uint32_t ack_ms = 0, std::uint32_t retries = 0, std::uint32_t window = 4)
      : a('A', mask, traced, ack_ms, retries, window), b('B', mask, traced, ack_ms, retries, window) {}
  /// Moves units until none is sent, at the current time.
  void Settle() {
    for (int quiet = 0, i = 0; quiet < 2 && i < 2000; ++i) {
      const bool x = Move(a, b), y = Move(b, a);
      quiet = (x || y) ? 0 : quiet + 1;
    }
  }
  /// Moves the clock ms milliseconds, a tick of both sides and a Settle at each.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; ++i) {
      a.now = b.now = ++now;
      (void)tpp_link_tick(a.l(), now);
      (void)tpp_link_tick(b.l(), now);
      Settle();
    }
  }
  /// The handshake (nonces 0x1111 and 0x2222); true when both are OPEN. The logs and the wire record are empty afterwards, unless keep is true.
  bool Open(bool keep = false) {
    (void)tpp_link_transport_up(a.l(), 0x1111U, now);
    (void)tpp_link_transport_up(b.l(), 0x2222U, now);
    Run(50);
    if (!keep) {
      a.log.ev.clear(), b.log.ev.clear(), wire.clear(), sent = 0;
    }
    return tpp_link_get_state(a.l()) == TPP_LINK_STATE_OPEN && tpp_link_get_state(b.l()) == TPP_LINK_STATE_OPEN;
  }
  Side a, b;                            ///< The sides.
  std::uint64_t now = 1000;             ///< The clock.
  std::vector<std::string> wire;        ///< Every unit sent as "A> hex", with "!" before a dropped one.
  std::function<bool(char, int)> drop;  ///< The fate of a unit: true drops it.
  int sent = 0;                         ///< The units sent since Open().

 private:
  /// Takes every unit src has, records it, and gives it to dst unless drop says it is lost; true when there was one.
  bool Move(Side& src, Side& dst) {
    bool any = false;
    for (;;) {
      std::uint8_t out[600];
      std::uint32_t n = 0;
      if (tpp_link_poll_send(src.l(), out, sizeof out, &n, now) != TPP_LINK_OK || n == 0) {
        return any;
      }
      ++sent;
      const bool lost = drop && drop(src.name(), sent);
      std::string s = lost ? "!" : "";
      s += src.name();
      s += "> ";
      for (std::uint32_t i = 0; i < n; ++i) {
        s += "0123456789ABCDEF"[out[i] >> 4], s += "0123456789ABCDEF"[out[i] & 15];
      }
      wire.push_back(s);
      if (!lost) {
        (void)tpp_link_receive(dst.l(), out, n, now);
      }
      any = true;
    }
  }
};

}  // namespace tpp_test

#endif  // TPP_TESTS_TRACE_RIG_H_
