// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/jump_rig.h Two real links of the C core on a wire in memory,
 * for the tests of a clock that jumps forward (forward_jump_test.cc): each side has its
 * own clock, the wire can be cut, and a side can sleep (its clock jumps in one step, as
 * after a tickless idle or a light sleep) while the other one runs on its timers. api.md
 * section 7.1. @ingroup link_tests */
#ifndef TPP_TESTS_SESSION_JUMP_RIG_H_
#define TPP_TESTS_SESSION_JUMP_RIG_H_

#include <cstdint>
#include <vector>

#include "link/tests/session/jump_end.h"
#include "tpp/link.h"

namespace tpp_test {

/// Which clock jumps in Sleep.
enum class Sleeper {
  /// both sides, in one step: no packet is lost (two devices that slept together, or a
  /// skip of the clock)
  kBoth,
  /// side a only: the wire is cut for the time, side b runs on its timers, and a packet
  /// of b is lost
  kA,
  kAKeeps  ///< side a only, with its radio keeping what b sends: the units wait and a
           ///< takes them first, at the new time, before its first tick
};

/// Side a and side b joined by a wire that moves each unit at once, with the clocks of
/// both and the wire's cut.
class JumpPair {
 public:
  /// Moves units both ways until none is left, each side at its own clock. Nothing moves
  /// while the wire is cut.
  void Settle() {
    for (int quiet = 0, i = 0; quiet < 2 && i < 2000; ++i) {
      const bool x = Move(a, b), y = Move(b, a);
      quiet = (x || y) ? 0 : quiet + 1;
    }
  }
  /// Moves both clocks one millisecond at a time, ticking and settling, for ms
  /// milliseconds.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; ++i) {
      ++a.now, ++b.now;
      (void)tpp_link_tick(a.l(), a.now), (void)tpp_link_tick(b.l(), b.now);
      Settle();
    }
  }
  /// The handshake with two nonces; true when both sides are OPEN. The events of the
  /// handshake are forgotten.
  bool Open() {
    (void)tpp_link_transport_up(a.l(), 0x11223344U, a.now),
        (void)tpp_link_transport_up(b.l(), 0xD4C3B2A1U, b.now);
    Run(50);
    a.events.clear(), b.events.clear();
    return tpp_link_get_state(a.l()) == TPP_LINK_STATE_OPEN &&
           tpp_link_get_state(b.l()) == TPP_LINK_STATE_OPEN;
  }
  /// Takes one unit of side from and throws it away (a packet in flight that is lost);
  /// false when it had none.
  static bool Drop(JumpEnd& from) {
    return Carry(from, nullptr);
  }
  /// Takes one unit of from and gives it to to (the others stay in from); false when it
  /// had none.
  static bool Carry(JumpEnd& from, JumpEnd& to) {
    return Carry(from, &to);
  }
  /// The sleep of ms milliseconds: one clock step (both sides, or a with b running on its
  /// own deadlines and the wire cut), then one entry point of each and a settle.
  void Sleep(std::uint64_t ms, Sleeper who) {
    const std::uint64_t target = a.now + ms;
    if (who != Sleeper::kBoth) {
      keeping = who == Sleeper::kAKeeps;
      cut = true;
      kept.clear();
      for (int i = 0; i < 100000;
           ++i) {  // b is awake: its own timers run at their deadlines, and what it sends
                   // is lost (or kept, for kAKeeps)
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
      (void)tpp_link_receive(a.l(), u.data(), static_cast<std::uint32_t>(u.size()),
                             a.now);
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
  /// Takes one unit of from and gives it to to unless that is null; false when from had
  /// none.
  static bool Carry(JumpEnd& from, JumpEnd* to) {
    std::uint8_t out[600];
    std::uint32_t n = 0;
    if (tpp_link_poll_send(from.l(), out, sizeof out, &n, from.now) != TPP_LINK_OK ||
        n == 0) {
      return false;
    }
    if (to != nullptr) {
      (void)tpp_link_receive(to->l(), out, n, to->now);
    }
    return true;
  }
  /// Takes every unit src has ready and gives it to dst unless the wire is cut (and, with
  /// keeping, keeps those of b); true when there was one.
  bool Move(JumpEnd& src, JumpEnd& dst) {
    if (&src == &a && cut && keeping) {
      return false;  // a is asleep: it sends nothing
    }
    bool any = false;
    for (;;) {
      std::uint8_t out[600];
      std::uint32_t n = 0;
      if (tpp_link_poll_send(src.l(), out, sizeof out, &n, src.now) != TPP_LINK_OK ||
          n == 0) {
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
