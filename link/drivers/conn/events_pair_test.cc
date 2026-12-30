// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/events_pair_test.cc Two Connections over a scripted driver
 * with an events hook: an acknowledged publish goes only after UP, the session is lost on
 * DOWN, and the next UP opens a new one with another nonce (api.md section 7.1).
 * @ingroup link_conn */
#include <cstring>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/conn/cpp_script.h"

namespace tpp_events {
namespace {
/// A message of one number, as four bytes.
struct Note {
  std::uint32_t value = 0;  ///< The number.
};
}  // namespace
}  // namespace tpp_events

/// The codec of Note: four bytes, little endian.
template <> struct tpp::link::CodecFor<tpp_events::Note> {
  /// Writes the four bytes; BufferTooSmall when out is shorter.
  static Result<std::size_t> encode(const tpp_events::Note& v, std::span<std::byte> out) {
    if (out.size() < 4) {
      return Status::BufferTooSmall;
    }
    for (std::uint32_t i = 0; i < 4; ++i) {
      out[i] = static_cast<std::byte>(v.value >> (8 * i));
    }
    return std::size_t{4};
  }
  /// Reads the four bytes; InvalidArgument for another size.
  static Result<tpp_events::Note> decode(std::span<const std::byte> in) {
    tpp_events::Note v;
    if (in.size() != 4) {
      return Status::InvalidArgument;
    }
    for (std::uint32_t i = 0; i < 4; ++i) {
      v.value |= static_cast<std::uint32_t>(in[i]) << (8 * i);
    }
    return v;
  }
};

namespace {

using namespace events_cpp;  // NOLINT: the names of the scripted driver
using tpp::link::Rpc;
using tpp::link::State;
using tpp_events::Note;

constexpr tpp::link::Topic<Note> kNote{.id = 32, .channel = 1, .acknowledged = true};

/// What B received and what A was told.
struct Seen {
  std::vector<std::uint32_t> notes;  ///< Notes handed to B's handler.
  std::vector<Rpc> results;          ///< Final statuses of A's publishes.
};

/// Two connections joined by their scripts, a clock the test moves and the handler of B.
struct Pair {
  /// Joins the two scripts and starts B's handler.
  Pair() {
    a.script.peer = &b.script;
    b.script.peer = &a.script;
    b.conn->on(kNote, [this](const Note& n) -> tpp::link::Status {
      seen.notes.push_back(n.value);
      return tpp::link::Status::Ok;
    });
  }
  /// Moves the clock ms milliseconds, pumping both ends twice at each.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; ++i) {
      ++now;
      for (int round = 0; round < 2; ++round) {
        a.conn.pump(now);
        b.conn.pump(now);
      }
    }
  }
  /// Both ends get the event of the transport.
  void Event(std::uint32_t kind, std::uint32_t unit = 0) {
    a.script.Event(kind, unit);
    b.script.Event(kind, unit);
  }
  /// A publishes n; the status of the call.
  tpp::link::Status Publish(std::uint32_t n) {
    return a.conn->publish(kNote, Note{n}, now,
                           [this](Rpc r) { seen.results.push_back(r); });
  }
  Seen seen;                 ///< What happened.
  Device a{0, &kBoth};       ///< The end that publishes.
  Device b{1, &kBoth};       ///< The end that receives.
  std::uint64_t now = 1000;  ///< The clock in milliseconds.
};

TEST(ConnEventsPair, APublishGoesOnlyAfterUpAndIsAcknowledged) {
  Pair p;
  p.Run(50);  // no UP: nothing starts, nothing is sent
  EXPECT_TRUE(p.a.State() == State::Closed);
  EXPECT_TRUE(p.b.State() == State::Closed);
  EXPECT_TRUE(p.a.script.sent.empty());
  EXPECT_TRUE(p.b.script.sent.empty());
  EXPECT_EQ(g_source[0].calls + g_source[1].calls, 0U);
  EXPECT_FALSE(p.Publish(1).ok());  // there is no session yet
  p.Event(TPP_LINK_CONN_UP, 100);
  p.Run(50);
  ASSERT_TRUE(p.a.State() == State::Open);
  ASSERT_TRUE(p.b.State() == State::Open);
  EXPECT_EQ(p.a.Mtu(), 100U);  // the unit size of the UP, not the facts'
  EXPECT_EQ(p.b.Mtu(), 100U);
  EXPECT_TRUE(p.seen.notes.empty());
  EXPECT_TRUE(p.Publish(7).ok());
  p.Run(10);
  ASSERT_EQ(p.seen.notes.size(), 1U);
  EXPECT_EQ(p.seen.notes[0], 7U);
  ASSERT_EQ(p.seen.results.size(), 1U);
  EXPECT_TRUE(p.seen.results[0] == Rpc::Ok);
}

TEST(ConnEventsPair, DownLosesTheSessionAndTheNextUpOpensANewOneWithAnotherNonce) {
  Pair p;
  p.Event(TPP_LINK_CONN_UP, 100);
  p.Run(50);
  ASSERT_TRUE(p.a.State() == State::Open);
  const std::uint32_t first =
      p.a.script.sent.empty() ? 0U : HelloNonce(p.a.script.sent.front());
  p.Event(TPP_LINK_CONN_DOWN);
  p.Run(1);
  EXPECT_TRUE(p.a.State() == State::Closed);
  EXPECT_TRUE(p.b.State() == State::Closed);
  p.a.script.queue.clear();  // what was on the way is lost with the connection
  p.b.script.queue.clear();
  p.a.script.sent.clear();
  p.Run(50);  // down: nothing starts again by itself
  EXPECT_TRUE(p.a.State() == State::Closed);
  EXPECT_TRUE(p.a.script.sent.empty());
  EXPECT_FALSE(p.Publish(2).ok());
  p.Event(TPP_LINK_CONN_UP, 60);
  p.Run(50);
  ASSERT_TRUE(p.a.State() == State::Open);
  ASSERT_TRUE(p.b.State() == State::Open);
  EXPECT_EQ(p.a.Mtu(), 60U);
  ASSERT_FALSE(p.a.script.sent.empty());
  const std::uint32_t second = HelloNonce(p.a.script.sent.front());
  EXPECT_NE(first, 0U);
  EXPECT_NE(second, 0U);
  EXPECT_NE(first, second);  // a new attempt: the source was asked again
  EXPECT_TRUE(p.Publish(3).ok());
  p.Run(10);
  ASSERT_EQ(p.seen.notes.size(), 1U);
  EXPECT_EQ(p.seen.notes[0], 3U);
  ASSERT_EQ(p.seen.results.size(), 1U);
  EXPECT_TRUE(p.seen.results[0] == Rpc::Ok);
}

}  // namespace
