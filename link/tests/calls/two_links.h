// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/two_links.h Two real links of the C core, joined by a wire in
 * memory that records every packet, for the tests of both sides at once (twoway_test.cc).
 * Each side has an on_request that replies at once with the same bytes, an on_result that
 * logs, and a clock the test moves. The handshake is real. @ingroup link_tests */
#ifndef TPP_TESTS_CALLS_TWO_LINKS_H_
#define TPP_TESTS_CALLS_TWO_LINKS_H_

#include <cstdint>
#include <string>
#include <vector>

#include "tpp/link.h"

namespace tpp_test {

/// One side: a link, its configuration and what its application saw.
class Side {
 public:
  /// Builds the link with tx_slots transmit slots and max_calls call entries (0 =
  /// default); name is its letter in the trace. Check ok().
  Side(char name, std::uint32_t tx_slots, std::uint32_t max_calls) : name_(name) {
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
    cfg_.tx_slots = tx_slots;
    cfg_.max_calls = max_calls;
    cfg_.names_count = 3;
    cfg_.names_digest = kDigests[3];
    cfg_.names_prefix_digests = kDigests;
    cfg_.schema_digest = 0xBCA9AFE5U;
    cfg_.user = this;
    cfg_.on_request = &Side::OnRequest;
    mem_.assign((tpp_link_state_size(&cfg_) + 7U) / 8U + 1U, 0U);
    rc_ = tpp_link_init(mem_.data(), tpp_link_state_size(&cfg_), &cfg_, &link_);
  }
  /// Releases the link.
  ~Side() {
    (void)tpp_link_deinit(link_);
  }
  /// Not copyable.
  Side(const Side&) = delete;
  /// Not assignable.
  Side& operator=(const Side&) = delete;
  /// The link.
  tpp_link* l() {
    return link_;
  }
  /// True when the link was initialised.
  bool ok() const {
    return rc_ == TPP_LINK_OK;
  }
  /// Calls method id on channel (deadline_ms, payload of one byte); the result goes to
  /// results. Returns the code of tpp_link_call; *call_id is the call.
  std::int32_t Call(std::uint32_t channel, std::uint32_t id, std::uint32_t deadline_ms,
                    std::uint64_t at, std::uint32_t* call_id) {
    static const std::uint8_t kPayload[1] = {0x08};
    tpp_link_call_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = kPayload;
    a.payload_len = 1;
    a.user = this;
    a.on_result = &Side::OnResult;
    a.channel = channel;
    a.id = id;
    a.deadline_ms = deadline_ms;
    return tpp_link_call(link_, &a, call_id, at);
  }
  /// The letter of this side in the trace.
  char name() const {
    return name_;
  }
  /// The status of every call this side issued that ended, in the order they ended.
  std::vector<std::uint32_t> results;
  /// What the handler does with a request: replies inside on_request and returns OK
  /// whatever the reply returned (kGiveUp), replies inside and returns BUSY when the
  /// reply was refused so that the caller sends again (kBusy, what Reply::ok's
  /// documentation advises), or keeps the call in held (kDefer).
  enum class Mode : std::uint8_t {
    kGiveUp,
    kBusy,
    kDefer
  };
  /// The handler's mode (default kGiveUp).
  Mode mode = Mode::kGiveUp;
  /// Replies to the call id with one byte at time at; the code of tpp_link_reply (what a
  /// deferred reply does).
  std::int32_t Reply(std::uint32_t call_id, std::uint64_t at) {
    static const std::uint8_t kAnswer[1] = {0x10};
    return tpp_link_reply(link_, call_id, 0, kAnswer, 1, at);
  }
  /// The call ids of the requests the handler received, in order.
  std::vector<std::uint32_t> served;
  /// The call ids kept in mode kDefer.
  std::vector<std::uint32_t> held;
  /// The clock the handler replies at.
  std::uint64_t now = 0;
  /// The status that the handler's reply() returned, for each request.
  std::vector<std::int32_t> reply_codes;
  /// What tpp_link_now_ms said inside the handler, for each request.
  std::vector<std::uint64_t> clock_in_handler;

 private:
  /// Logs the end of a call.
  static void OnResult(void* u, const tpp_link_result* r) {
    static_cast<Side*>(u)->results.push_back(r->status);
  }
  /// Records the request; replies at once with one byte, or keeps the call (see mode).
  static std::int32_t OnRequest(void* u, const tpp_link_request* r) {
    Side* s = static_cast<Side*>(u);
    s->served.push_back(r->call_id);
    s->clock_in_handler.push_back(tpp_link_now_ms(s->link_));
    if (s->mode == Mode::kDefer) {
      s->held.push_back(r->call_id);
      return TPP_LINK_OK;
    }
    const std::int32_t rc = s->Reply(r->call_id, s->now);
    s->reply_codes.push_back(rc);
    return rc != TPP_LINK_OK && s->mode == Mode::kBusy ? TPP_LINK_E_BUSY : TPP_LINK_OK;
  }
  char name_;                       ///< The letter in the trace.
  tpp_link_config cfg_ = {};        ///< The configuration.
  std::vector<std::uint64_t> mem_;  ///< The caller memory of the link.
  tpp_link* link_ = nullptr;        ///< The link.
  std::int32_t rc_ = 0;             ///< The result of tpp_link_init.
};

/// The two sides, joined by a wire that moves each unit at once and records it as "A>
/// hex" or "B> hex".
class TwoLinks {
 public:
  /// Two sides with the given transmit slots and call entries each.
  explicit TwoLinks(std::uint32_t tx_slots = 0, std::uint32_t max_calls = 0)
      : a('A', tx_slots, max_calls), b('B', tx_slots, max_calls) {}
  /// Moves units between the sides until none is sent, at the current time.
  void Settle() {
    for (int quiet = 0, i = 0; quiet < 2 && i < 2000; ++i) {
      const bool from_a = Move(a, b);
      const bool from_b = Move(b, a);
      quiet = (from_a || from_b) ? 0 : quiet + 1;
    }
  }
  /// Moves the clock ms milliseconds, one at a time, running the timers and settling at
  /// each.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; ++i) {
      ++now;
      a.now = b.now = now;
      (void)tpp_link_tick(a.l(), now);
      (void)tpp_link_tick(b.l(), now);
      Settle();
    }
  }
  /// The handshake: both sides up with different nonces; true when both are OPEN. The
  /// trace is empty afterwards.
  bool Open() {
    (void)tpp_link_transport_up(a.l(), 0x11223344U, now);
    (void)tpp_link_transport_up(b.l(), 0xD4C3B2A1U, now);
    Run(50);
    trace.clear();
    return tpp_link_get_state(a.l()) == TPP_LINK_STATE_OPEN &&
           tpp_link_get_state(b.l()) == TPP_LINK_STATE_OPEN;
  }
  /// The side that sends first in a step is a; the other is b.
  Side a, b;
  /// The clock in milliseconds.
  std::uint64_t now = 1000;
  /// Every unit, in the order it was sent, as "A> hex" or "B> hex".
  std::vector<std::string> trace;

 private:
  /// Takes every unit src has ready and gives it to dst; true when there was one.
  bool Move(Side& src, Side& dst) {
    bool any = false;
    for (;;) {
      std::uint8_t out[600];
      std::uint32_t n = 0;
      if (tpp_link_poll_send(src.l(), out, sizeof out, &n, now) != TPP_LINK_OK ||
          n == 0) {
        return any;
      }
      std::string s(1, src.name());
      s += "> ";
      for (std::uint32_t i = 0; i < n; ++i) {
        s += "0123456789ABCDEF"[out[i] >> 4], s += "0123456789ABCDEF"[out[i] & 15];
      }
      trace.push_back(s);
      (void)tpp_link_receive(dst.l(), out, n, now);
      any = true;
    }
  }
};

}  // namespace tpp_test

#endif  // TPP_TESTS_CALLS_TWO_LINKS_H_
