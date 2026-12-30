// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/stream/stream_window_test.cc The window of streaming calls in
 * Limits (spec.md sections 3.4 and 7.7): the default, the cut to the build's maximum, 0
 * for off, the byte of the HELLO that carries it, and the event codes and arguments that
 * streaming added. With the feature built out the member changes no byte.
 * @ingroup link_tests */
#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/support/features.h"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {
namespace {

/// kLimits with another window.
constexpr Limits WithWindow(std::uint32_t w) {
  Limits l = kLimits;
  l.stream_window = w;
  return l;
}

constexpr std::uint32_t kMax = TPP_LINK_STREAM_WINDOW_MAX;
static_assert(Limits{}.stream_window == 4 && Limits{}.valid() && WithWindow(200).valid());
static_assert(Limits{}.window() == (kMax < 4 ? kMax : 4) && WithWindow(0).window() == 0 &&
              WithWindow(200).window() == kMax);
static_assert(WithWindow(15).window() == (kMax < 15 ? kMax : 15) &&
              WithWindow(1).window() == (kMax < 1 ? kMax : 1));
static_assert(static_cast<std::uint32_t>(Ev::RequestEnd) == TPP_LINK_EV_REQUEST_END &&
              static_cast<std::uint32_t>(Ev::StreamFailed) == TPP_LINK_EV_STREAM_FAILED);
static_assert(static_cast<std::uint32_t>(Side::Caller) == TPP_LINK_SIDE_CALLER &&
              static_cast<std::uint32_t>(Side::Callee) == TPP_LINK_SIDE_CALLEE);

/// Byte 15 of the first HELLO that a link of limits L sends: its capabilities (spec.md
/// section 3.4).
template <Limits L> std::uint32_t HelloCapabilities() {
  Wire w;
  Port port(w, 0);
  Link<L> a(MakeConfig(), port.facts());
  a.pump(port, 1000);
  if (w.q[1].empty() || w.q[1].front().size() < 18) {
    return 0xFFU;
  }
  return w.q[1].front()[15];
}

TEST(StreamWindow, TheDefaultIsFourWhereTheBuildStreams) {
  EXPECT_EQ(Limits{}.window(), kStreamingBuilt ? 4U : 0U);
  EXPECT_EQ(Limits{}.stream_window, 4U);  // what is asked; the build decides what is used
}

TEST(StreamWindow, TheHelloCarriesTheWindowInTheHighNibble) {
  EXPECT_EQ(HelloCapabilities<kLimits>() >> 4, kStreamingBuilt ? 4U : 0U);
  EXPECT_EQ(HelloCapabilities<WithWindow(0)>() >> 4, 0U);
  EXPECT_EQ(HelloCapabilities<WithWindow(1)>() >> 4, kStreamingBuilt ? 1U : 0U);
  EXPECT_EQ(HelloCapabilities<WithWindow(15)>() >> 4, kStreamingBuilt ? 15U : 0U);
  EXPECT_EQ(HelloCapabilities<WithWindow(200)>() >> 4,
            kStreamingBuilt ? kMax : 0U);  // cut, not refused
  EXPECT_EQ(HelloCapabilities<WithWindow(7)>() & 0x0Fu,
            1U);  // the transport is reliable and ordered: bit 0 as before
}

TEST(StreamWindow, ALinkWithAnyWindowInitialises) {
  Wire w;
  const Port port(w, 0);
  const Link<WithWindow(0)> off(MakeConfig(), port.facts());
  const Link<WithWindow(15)> full(MakeConfig(), port.facts());
  const Link<WithWindow(200)> cut(MakeConfig(), port.facts());
  EXPECT_TRUE(off.ok() && full.ok() && cut.ok());
}

TEST(StreamWindow, WithoutTheFeatureTheMemberChangesNoByte) {
  TPP_SKIP_WITH_STREAMING();
  EXPECT_EQ(sizeof(Link<WithWindow(0)>), sizeof(Link<WithWindow(15)>));
  EXPECT_EQ(HelloCapabilities<WithWindow(0)>(), HelloCapabilities<WithWindow(15)>());
}

TEST(StreamWindow, TheEventKeepsItsSecondArgument) {
  EXPECT_EQ((Event{Ev::Open, 3}).arg2, 0);
  EXPECT_EQ((Event{Ev::StreamFailed, 7, 14}).arg2, 14);
}

}  // namespace
}  // namespace tpp_test
