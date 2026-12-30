// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/api/open_test.cc Two links joined by an in-memory queue reach
 * OPEN; the handshake outcomes the application sees (events, peer info).
 * @ingroup link_tests */
#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/support/features.h"

namespace tpp_test {
namespace {

TEST(Open, TwoLinksReachOpen) {
  Pair<> p;
  ASSERT_TRUE(p.a.ok());
  ASSERT_TRUE(p.b.ok());
  EXPECT_TRUE(p.a.state() == State::Closed);
  EXPECT_TRUE(p.Open());
  tpp_link_peer_info info;
  ASSERT_TRUE(p.a.peer_info(info));
  EXPECT_EQ(info.state, static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  EXPECT_EQ(info.agreed_names, 4U);
  EXPECT_EQ(info.schemas_equal, 1U);
  EXPECT_EQ(info.tx_codec, static_cast<std::int32_t>(TPP_LINK_CODEC_PROTOBUF));
}

TEST(Open, EventsOpenIsRaisedOnBothEnds) {
  Pair<> p;
  std::vector<Event> ea, eb;
  p.a.on_event([&ea](const Event& e) { ea.push_back(e); });
  p.b.on_event([&eb](const Event& e) { eb.push_back(e); });
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(!ea.empty());
  ASSERT_TRUE(!eb.empty());
  EXPECT_TRUE(ea.front().code == Ev::Open);
  EXPECT_EQ(ea.front().arg, 4);
  EXPECT_TRUE(eb.front().code == Ev::Open);
}

TEST(Open, PumpWaitsForTheTransportAndStartsOnConnected) {
  Pair<> p;
  p.pa.up = p.pb.up = false;
  p.Run(20);
  EXPECT_TRUE(p.a.state() == State::Closed);
  p.pa.up = p.pb.up = true;
  EXPECT_TRUE(p.Open());
  p.pa.up = false;  // the link below went down: the session ends
  p.Run(5);
  EXPECT_TRUE(p.a.state() == State::Closed);
}

TEST(Open, ManualUpAndDownForATransportWithEvents) {
  Wire w;
  Port pa(w, 0), pb(w, 1);
  struct Plain {  // a Transport without connected(): the application calls up and down
    Port& p;
    Facts facts() const {
      return p.facts();
    }
    Status send(std::span<const std::byte> u) {
      return p.send(u);
    }
    Result<std::size_t> receive(std::span<std::byte> b) {
      return p.receive(b);
    }
  } ta{pa}, tb{pb};
  static_assert(Transport<Plain> && !ConnectionAware<Plain>);
  Link<kLimits> a(MakeConfig(), pa.facts()), b(MakeConfig(), pb.facts());
  EXPECT_ST(a.up(0x1111, 10), Ok);
  EXPECT_ST(b.up(0x2222, 10), Ok);
  for (std::uint64_t t = 10; t < 40; ++t) {
    for (int i = 0; i < 20; ++i) {
      a.pump(ta, t), b.pump(tb, t);
    }
  }
  EXPECT_TRUE(a.state() == State::Open && b.state() == State::Open);
  EXPECT_ST(a.down(50), Ok);
  EXPECT_TRUE(a.state() == State::Closed);
}

TEST(Open, NamesThatDifferAreReportedAndNoIdIsUsable) {
  Pair<> p(MakeConfig(), MakeConfig(4, 0xDEAD));
  std::vector<Event> ea;
  p.a.on_event([&ea](const Event& e) { ea.push_back(e); });
  p.Run(50);
  bool differ = false;
  for (const Event& e : ea) {
    differ = differ || e.code == Ev::NamesDiffer;
  }
  EXPECT_TRUE(differ);
  constexpr Topic<Blob> t{.id = 32, .channel = 1};
  const Blob b;
  EXPECT_ST(p.a.publish(t, b, p.now), UnknownId);
}

TEST(Open, AnInitFailureIsAStatusNotACrash) {
  TPP_SKIP_WITHOUT_STREAM();
  Wire w;
  const Port bad(w, 0, 300);  // an mtu above Limits::mtu
  Link<kLimits> a(MakeConfig(), bad.facts());
  EXPECT_FALSE(a.ok());
  EXPECT_ST(a.status(), InvalidArgument);
  EXPECT_ST(a.up(1, 0), InvalidArgument);
  constexpr Topic<Blob> t{.id = 32, .channel = 1};
  EXPECT_FALSE(a.publish(t, Blob{}, 0));
  const Link<kLimits> s(
      MakeConfig(), Facts{.mtu = 20});  // no boundaries: a stream needs Limits::stream
  EXPECT_ST(s.status(), BufferTooSmall);
}

}  // namespace
}  // namespace tpp_test
