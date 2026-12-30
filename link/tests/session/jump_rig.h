// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/session/jump_rig.h Two real links of the C core on a wire in memory, for the tests of a clock that jumps forward (forward_jump_test.cc): each side has its own clock, the wire can be
 * cut, and a side can sleep (its clock jumps in one step, as after a tickless idle or a light sleep) while the other one runs on its timers. api.md section 7.1. @ingroup link_tests */
#ifndef TPP_TESTS_SESSION_JUMP_RIG_H_
#define TPP_TESTS_SESSION_JUMP_RIG_H_

#include <cstdint>
#include <vector>

#include "tpp/link.h"

namespace tpp_test {

/// One side: a link, its clock and what its application saw.
class JumpEnd {
 public:
  /// Builds the link (window 2, 4 calls); check ok().
  JumpEnd() {
    static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U, 0x14BBBE7FU};
    static const std::uint8_t kCodec[1] = {TPP_LINK_CODEC_PROTOBUF};
    cfg_.struct_size = sizeof(cfg_), cfg_.abi_version = TPP_LINK_ABI_VERSION, cfg_.codecs = kCodec, cfg_.codecs_len = 1;
    cfg_.transport_flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;
    cfg_.max_packet = 244, cfg_.mtu = 244, cfg_.stream_window = 2, cfg_.names_count = 3, cfg_.names_digest = kDigests[3];
    cfg_.names_prefix_digests = kDigests, cfg_.schema_digest = 0xBCA9AFE5U, cfg_.user = this;
    cfg_.on_message = &OnMessage, cfg_.on_request = &OnRequest, cfg_.on_item = &OnItem, cfg_.on_event = &OnEvent;
    mem_.assign((tpp_link_state_size(&cfg_) + 7U) / 8U + 1U, 0U);
    if (tpp_link_init(mem_.data(), tpp_link_state_size(&cfg_), &cfg_, &link_) != TPP_LINK_OK) {
      link_ = nullptr;
    }
  }
  /// Releases the link.
  ~JumpEnd() {
    (void)tpp_link_deinit(link_);
  }
  /// Not copyable.
  JumpEnd(const JumpEnd&) = delete;
  /// Not assignable.
  JumpEnd& operator=(const JumpEnd&) = delete;
  /// The link.
  tpp_link* l() {
    return link_;
  }
  /// One counter (0 when the counters are built out).
  std::uint32_t Count(std::uint32_t tpp_link_counters::* field) {
    tpp_link_counters c = {};
    c.struct_size = sizeof(c), c.abi_version = TPP_LINK_ABI_VERSION;
    return tpp_link_get_counters(link_, &c) == TPP_LINK_OK ? c.*field : 0U;
  }
  /// How many events with this code were reported.
  std::uint32_t Events(std::uint32_t code) const {
    std::uint32_t n = 0;
    for (std::uint32_t c : events) {
      n += c == code ? 1U : 0U;
    }
    return n;
  }
  /// A call on a channel (1 unless given) with a body of one byte and this deadline; its end is added to results. Returns the code of tpp_link_call; the call id is in id.
  std::int32_t Call(std::uint32_t deadline_ms, std::uint32_t* id, std::uint32_t channel = 1) {
    static const std::uint8_t kBody[1] = {0x08};
    tpp_link_call_args a = {};
    a.struct_size = sizeof(a), a.abi_version = TPP_LINK_ABI_VERSION, a.payload = kBody, a.payload_len = 1, a.user = this;
    a.on_result = &OnResult, a.channel = channel, a.id = 33, a.deadline_ms = deadline_ms;
    return tpp_link_call(link_, &a, id, now);
  }
  /// An acknowledged publish on channel 1 with this many zero bytes (up to 1000; one packet carries 244 bytes at most); its end is added to results.
  std::int32_t PublishAcked(std::uint32_t payload_len = 0) {
    static const std::uint8_t kZeros[1000] = {};
    tpp_link_publish_args a = {};
    a.struct_size = sizeof(a), a.abi_version = TPP_LINK_ABI_VERSION, a.channel = 1, a.id = 32, a.flags = TPP_LINK_PUB_ACK;
    a.payload = payload_len != 0 ? kZeros : nullptr, a.payload_len = payload_len;
    a.user = this, a.on_result = &OnResult;
    return tpp_link_publish(link_, &a, now);
  }
  /// A PING; its end is added to results. Returns the code of tpp_link_ping.
  std::int32_t Ping() {
    return tpp_link_ping(link_, this, &OnResult, now);
  }
  /// The clock of this side in milliseconds.
  std::uint64_t now = 1000;
  /// The status of every call and acknowledged publish of this side that ended, in order.
  std::vector<std::uint32_t> results;
  /// The codes of the events, in order.
  std::vector<std::uint32_t> events;
  /// The call ids of the requests the application kept without a reply.
  std::vector<std::uint32_t> held;
  /// How many publishes and items were delivered to the application.
  std::uint32_t delivered = 0;

 private:
  /// Counts the publish.
  static std::int32_t OnMessage(void* u, const tpp_link_message*) {
    return ++static_cast<JumpEnd*>(u)->delivered, TPP_LINK_OK;
  }
  /// Counts the item (it is delivered, not consumed).
  static std::int32_t OnItem(void* u, const tpp_link_item*) {
    return ++static_cast<JumpEnd*>(u)->delivered, TPP_LINK_OK;
  }
  /// Keeps the request unanswered.
  static std::int32_t OnRequest(void* u, const tpp_link_request* r) {
    return static_cast<JumpEnd*>(u)->held.push_back(r->call_id), TPP_LINK_OK;
  }
  /// Records the event.
  static void OnEvent(void* u, const tpp_link_event* e) {
    static_cast<JumpEnd*>(u)->events.push_back(e->code);
  }
  /// Records the end of a call or publish.
  static void OnResult(void* u, const tpp_link_result* r) {
    static_cast<JumpEnd*>(u)->results.push_back(r->status);
  }
  tpp_link_config cfg_ = {};        ///< The configuration.
  std::vector<std::uint64_t> mem_;  ///< The caller memory of the link.
  tpp_link* link_ = nullptr;        ///< The link.
};

/// Which clock jumps in Sleep.
enum class Sleeper {
  kBoth,   ///< both sides, in one step: no packet is lost (two devices that slept together, or a skip of the clock)
  kA,      ///< side a only: the wire is cut for the time, side b runs on its timers, and a packet of b is lost
  kAKeeps  ///< side a only, with its radio keeping what b sends: the units wait and a takes them first, at the new time, before its first tick
};

/// Side a and side b joined by a wire that moves each unit at once, with the clocks of both and the wire's cut.
class JumpPair {
 public:
  /// Moves units both ways until none is left, each side at its own clock. Nothing moves while the wire is cut.
  void Settle() {
    for (int quiet = 0, i = 0; quiet < 2 && i < 2000; ++i) {
      const bool x = Move(a, b), y = Move(b, a);
      quiet = (x || y) ? 0 : quiet + 1;
    }
  }
  /// Moves both clocks one millisecond at a time, ticking and settling, for ms milliseconds.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; ++i) {
      ++a.now, ++b.now;
      (void)tpp_link_tick(a.l(), a.now), (void)tpp_link_tick(b.l(), b.now);
      Settle();
    }
  }
  /// The handshake with two nonces; true when both sides are OPEN. The events of the handshake are forgotten.
  bool Open() {
    (void)tpp_link_transport_up(a.l(), 0x11223344U, a.now), (void)tpp_link_transport_up(b.l(), 0xD4C3B2A1U, b.now);
    Run(50);
    a.events.clear(), b.events.clear();
    return tpp_link_get_state(a.l()) == TPP_LINK_STATE_OPEN && tpp_link_get_state(b.l()) == TPP_LINK_STATE_OPEN;
  }
  /// Takes one unit of side from and throws it away (a packet in flight that is lost); false when it had none.
  static bool Drop(JumpEnd& from) {
    return Carry(from, nullptr);
  }
  /// Takes one unit of from and gives it to to (the others stay in from); false when it had none.
  static bool Carry(JumpEnd& from, JumpEnd& to) {
    return Carry(from, &to);
  }
  /// The sleep of ms milliseconds: one clock step (both sides, or a with b running on its own deadlines and the wire cut), then one entry point of each and a settle.
  void Sleep(std::uint64_t ms, Sleeper who) {
    const std::uint64_t target = a.now + ms;
    if (who != Sleeper::kBoth) {
      keeping = who == Sleeper::kAKeeps;
      cut = true;
      kept.clear();
      for (int i = 0; i < 100000; ++i) {  // b is awake: its own timers run at their deadlines, and what it sends is lost (or kept, for kAKeeps)
        const std::uint64_t d = tpp_link_next_deadline(b.l());
        if (d == TPP_LINK_NO_DEADLINE || d > target) {
          break;
        }
        b.now = d > b.now ? d : b.now;
        (void)tpp_link_tick(b.l(), b.now);
        Move(b, a);
      }
      cut = false;
    }
    a.now = target, b.now = target;
    for (const std::vector<std::uint8_t>& u : kept) {
      (void)tpp_link_receive(a.l(), u.data(), static_cast<std::uint32_t>(u.size()), a.now);
    }
    kept.clear();
    (void)tpp_link_tick(a.l(), a.now), (void)tpp_link_tick(b.l(), b.now);
    Settle();
  }
  /// The first side.
  JumpEnd a;
  /// The second side.
  JumpEnd b;
  /// True while the wire drops every unit.
  bool cut = false;
  /// The units of b that the radio of a kept during its sleep (kAKeeps), in order.
  std::vector<std::vector<std::uint8_t>> kept;

 private:
  bool keeping = false;  ///< True while the units of b are kept for a (kAKeeps).
  /// Takes one unit of from and gives it to to unless that is null; false when from had none.
  static bool Carry(JumpEnd& from, JumpEnd* to) {
    std::uint8_t out[600];
    std::uint32_t n = 0;
    if (tpp_link_poll_send(from.l(), out, sizeof out, &n, from.now) != TPP_LINK_OK || n == 0) {
      return false;
    }
    if (to != nullptr) {
      (void)tpp_link_receive(to->l(), out, n, to->now);
    }
    return true;
  }
  /// Takes every unit src has ready and gives it to dst unless the wire is cut (and, with keeping, keeps those of b); true when there was one.
  bool Move(JumpEnd& src, JumpEnd& dst) {
    if (&src == &a && cut && keeping) {
      return false;  // a is asleep: it sends nothing
    }
    bool any = false;
    for (;;) {
      std::uint8_t out[600];
      std::uint32_t n = 0;
      if (tpp_link_poll_send(src.l(), out, sizeof out, &n, src.now) != TPP_LINK_OK || n == 0) {
        return any;
      }
      if (!cut) {
        (void)tpp_link_receive(dst.l(), out, n, dst.now);
      } else if (keeping && &src == &b) {
        kept.emplace_back(out, out + n);
      }
      any = true;
    }
  }
};

}  // namespace tpp_test

#endif  // TPP_TESTS_SESSION_JUMP_RIG_H_
