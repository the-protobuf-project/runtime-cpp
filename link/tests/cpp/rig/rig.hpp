// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/rig/rig.hpp A rig for the C++ layer tests: two Link objects
 * joined by an in-memory queue (a Port is each one's Transport), a clock the test moves,
 * and a Blob message whose payload size the test chooses. The handshake is real: HELLO,
 * SETUP, OPEN. @ingroup link_tests */
#ifndef TPP_TESTS_CPP_RIG_HPP_
#define TPP_TESTS_CPP_RIG_HPP_

#include <cstdint>
#include <cstring>
#include <deque>
#include <vector>

#include "gtest/gtest.h"
#include "tpp/link.hpp"

/** So that EXPECT_ST can name Status. */
using tpp::link::Status;

/// Passes when expr is Status::code (no streamed message: the stand-in tests/minigtest
/// has none).
#define EXPECT_ST(expr, code) EXPECT_TRUE((expr) == Status::code)

namespace tpp_test {

using namespace tpp::link;

/// The two directions of a link between two ports.
struct Wire {
  /// The units on their way to port 0 (index 0) and to port 1 (index 1).
  std::deque<std::vector<std::uint8_t>> q[2];
};

/// One end of a Wire: a Transport. A test can make it refuse sends (budget), disconnect,
/// or shrink the unit.
class Port {
 public:
  /// The port me (0 or 1) of w with the given unit size; stream true claims no boundaries
  /// (units are still whole, as frames).
  Port(Wire& w, int me, std::uint32_t mtu = 20, bool stream = false)
      : w_(w), me_(me), mtu_(mtu), stream_(stream) {}
  /// The facts: checked, ordered, reliable, and whole unless a stream.
  Facts facts() const {
    return {.mtu = mtu_,
            .boundaries = !stream_,
            .integrity = true,
            .ordered = true,
            .reliable = true};
  }
  /// Queues the unit for the other end, or refuses it (WouldBlock) while budget is 0; a
  /// budget above 0 counts down.
  Status send(std::span<const std::byte> u) {
    if (budget == 0) {
      ++refused;
      return Status::WouldBlock;
    }
    if (budget > 0) {
      --budget;
    }
    const auto* p = reinterpret_cast<const std::uint8_t*>(u.data());
    if (log != nullptr) {
      log->emplace_back(p, p + u.size());
    }
    if (!drop_all) {
      w_.q[1 - me_].emplace_back(p, p + u.size());
    }
    ++sent;
    return Status::Ok;
  }
  /// The next unit that arrived, or 0 bytes.
  Result<std::size_t> receive(std::span<std::byte> b) {
    auto& q = w_.q[me_];
    if (q.empty() || !up) {
      return std::size_t{0};
    }
    const std::size_t n = std::min(q.front().size(), b.size());
    std::memcpy(b.data(), q.front().data(), n);
    q.pop_front();
    return n;
  }
  /// Whether the link below is up.
  bool connected() const {
    return up;
  }
  /// Sends accepted before one is refused; -1 is no limit.
  int budget = -1;
  /// True makes send accept units and lose them.
  bool drop_all = false;
  /// False makes the port disconnected.
  bool up = true;
  /// Units accepted and units refused.
  int sent = 0, refused = 0;
  /// When set, every unit that send accepts is also appended here (the security tests
  /// read the wire).
  std::vector<std::vector<std::uint8_t>>* log = nullptr;

 private:
  Wire& w_;            ///< The wire.
  int me_;             ///< 0 or 1.
  std::uint32_t mtu_;  ///< The unit size.
  bool stream_;        ///< True: the facts have no boundaries.
};

/// The limits most tests use: channels 1..3 besides 0 (an even count: see CoreBugs in
/// size_test.cc), 256-byte messages, four handlers.
inline constexpr Limits kLimits{.max_packet = 244,
                                .mtu = 20,
                                .channels = 4,
                                .max_message = 256,
                                .rx_slots = 2,
                                .tx_slots = 2,
                                .max_calls = 2,
                                .handlers = 4};

/// The same limits with no parked replies (Limits::parked = 0): a reply that the core
/// refuses is WouldBlock, as before the layer kept it.
inline constexpr Limits kNoPark{.max_packet = 244,
                                .mtu = 20,
                                .channels = 4,
                                .max_message = 256,
                                .rx_slots = 2,
                                .tx_slots = 2,
                                .max_calls = 2,
                                .handlers = 4,
                                .parked = 0};

/// The nonce source of the rigs: a counter shared by all links of the process, so no two
/// links (and no two restarts) get the same value. Never 0.
inline std::uint32_t CountingNonce() {
  static std::uint32_t n = 0x1000;
  n += 0x10;
  return n;
}

/// The configuration of both ends: four names (ids 32..35), one codec, and CountingNonce
/// (pump never makes a nonce up).
inline Config MakeConfig(std::uint32_t names = 4, std::uint32_t digest = 0xBEEF,
                         Timers timers = {}) {
  return Config{.names = {.count = names, .digest = digest},
                .schema_digest = 0x1234,
                .codecs = {Codec::Protobuf},
                .timers = timers,
                .nonce = CountingNonce};
}

/// Two links, a Wire between them and a clock. a is the link on port 0, b on port 1.
template <Limits LA = kLimits, Limits LB = LA> struct Pair {
  /// Builds the links with the configurations ca and cb.
  explicit Pair(Config ca = MakeConfig(), Config cb = MakeConfig(),
                std::uint32_t mtu = 20)
      : pa(wire, 0, mtu, LA.stream),
        pb(wire, 1, mtu, LB.stream),
        a(ca, pa.facts()),
        b(cb, pb.facts()) {}
  /// Pumps both links once at the current time.
  void Step() {
    a.pump(pa, now);
    b.pump(pb, now);
  }
  /// Pumps without moving the clock until nothing is sent or queued for two rounds.
  void Settle() {
    for (int quiet = 0, i = 0; quiet < 2 && i < 2000; ++i) {
      const int before = pa.sent + pb.sent + pa.refused + pb.refused;
      Step();
      const bool idle = wire.q[0].empty() && wire.q[1].empty() &&
                        before == pa.sent + pb.sent + pa.refused + pb.refused;
      quiet = idle ? quiet + 1 : 0;
    }
  }
  /// Moves the clock ms milliseconds, one millisecond at a time, pumping both links at
  /// each.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; ++i) {
      ++now;
      Settle();
    }
  }
  /// Runs the handshake; true when both are OPEN.
  bool Open() {
    Run(50);
    return a.state() == State::Open && b.state() == State::Open;
  }
  /// The wire.
  Wire wire;
  /// The two ports.
  Port pa, pb;
  /// The two links.
  Link<LA> a;
  /// The second link.
  Link<LB> b;
  /// The clock in milliseconds.
  std::uint64_t now = 1000;
};

/// A message of n bytes of a pattern; its codec copies them as they are (raw bytes, up to
/// 600).
struct Blob {
  std::uint32_t n = 0;       ///< The number of bytes.
  std::uint8_t data[600]{};  ///< The bytes.
};

}  // namespace tpp_test

/// The codec of Blob: the bytes, as they are.
template <> struct tpp::link::CodecFor<tpp_test::Blob> {
  /// Copies the bytes; BufferTooSmall when out is shorter.
  static Result<std::size_t> encode(const tpp_test::Blob& v, std::span<std::byte> out) {
    if (out.size() < v.n) {
      return Status::BufferTooSmall;
    }
    std::memcpy(out.data(), v.data, v.n);
    return std::size_t{v.n};
  }
  /// Copies the bytes in; InvalidArgument above 600.
  static Result<tpp_test::Blob> decode(std::span<const std::byte> in) {
    tpp_test::Blob v;
    if (in.size() > sizeof v.data) {
      return Status::InvalidArgument;
    }
    v.n = static_cast<std::uint32_t>(in.size());
    std::memcpy(v.data, in.data(), in.size());
    return v;
  }
};

#endif  // TPP_TESTS_CPP_RIG_HPP_
