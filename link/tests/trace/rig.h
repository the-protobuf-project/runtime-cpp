// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/trace/rig.h Two real links of the C core with a trace hook each,
 * joined by a wire in memory (docs/tracing-events.md section 3). The wire moves each unit
 * at once, records it and drops the units a test names. A side is in side.h, what a hook
 * saw in log.h. @ingroup link_tests */
#ifndef TPP_TESTS_TRACE_RIG_H_
#define TPP_TESTS_TRACE_RIG_H_

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "link/tests/trace/side.h"
#include "tpp/link.h"

namespace tpp_test {

/// The two sides joined by the wire. drop(from, n) is true for the unit that side from
/// sends as the n-th unit of the whole wire (counted from 1 after Open()).
class Pair {
 public:
  /// Two sides; traced false builds them with no hook.
  explicit Pair(std::uint32_t mask = TPP_LINK_TRACE_DEFAULT, bool traced = true,
                std::uint32_t ack_ms = 0, std::uint32_t retries = 0,
                std::uint32_t window = 4)
      : a('A', mask, traced, ack_ms, retries, window),
        b('B', mask, traced, ack_ms, retries, window) {}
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
  /// The handshake (nonces 0x1111 and 0x2222); true when both are OPEN. The logs and the
  /// wire record are empty afterwards, unless keep is true.
  bool Open(bool keep = false) {
    (void)tpp_link_transport_up(a.l(), 0x1111U, now);
    (void)tpp_link_transport_up(b.l(), 0x2222U, now);
    Run(50);
    if (!keep) {
      a.log.ev.clear(), b.log.ev.clear(), wire.clear(), sent = 0;
    }
    return tpp_link_get_state(a.l()) == TPP_LINK_STATE_OPEN &&
           tpp_link_get_state(b.l()) == TPP_LINK_STATE_OPEN;
  }
  Side a, b;                 ///< The sides.
  std::uint64_t now = 1000;  ///< The clock.
  /// Every unit sent as "A> hex", with "!" before a dropped one.
  std::vector<std::string> wire;
  std::function<bool(char, int)> drop;  ///< The fate of a unit: true drops it.
  int sent = 0;                         ///< The units sent since Open().

 private:
  /// Takes every unit src has, records it, and gives it to dst unless drop says it is
  /// lost; true when there was one.
  bool Move(Side& src, Side& dst) {
    bool any = false;
    for (;;) {
      std::uint8_t out[600];
      std::uint32_t n = 0;
      if (tpp_link_poll_send(src.l(), out, sizeof out, &n, now) != TPP_LINK_OK ||
          n == 0) {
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
