// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/api/nonce_test.cc The nonce of the handshake that LinkBase::pump
 * starts (spec.md section 8.1: unpredictable, never 0): the application's source, used as
 * it is. With no source, or one that gives 0, pump refuses as the conn layer of the C
 * core does (InvalidArgument, Io): the link stays Closed, nothing is sent, nonce_status()
 * says why, and pump asks again after 100 ms. Nothing is made up from the address or the
 * clock. @ingroup link_tests */
#include <cstdint>

#include "link/tests/cpp/rig/rig.hpp"

namespace {

using namespace tpp_test;

/// What the source of these tests gives next (0: no value), and how often it was asked.
std::uint32_t g_value = 0;
int g_calls = 0;
/// The source of the tests.
std::uint32_t Source() {
  ++g_calls;
  return g_value;
}

/// The nonce of the HELLO that is the first unit on the wire to port 1: bytes 2 to 5,
/// little endian (spec.md section 3.4).
std::uint32_t HelloNonce(const Wire& w) {
  const auto& u = w.q[1].front();
  return static_cast<std::uint32_t>(u[2]) | static_cast<std::uint32_t>(u[3]) << 8 |
         static_cast<std::uint32_t>(u[4]) << 16 | static_cast<std::uint32_t>(u[5]) << 24;
}

/// One link on port 0 of a wire, with the source of the test (or none), and a connected
/// port.
struct One {
  /// With the source Source when with_source, else none.
  explicit One(bool with_source) : port(wire, 0), link(Cfg(with_source), port.facts()) {
    g_calls = 0;
  }
  /// The configuration of the rigs, with the nonce source asked for.
  static Config Cfg(bool with_source) {
    Config c = MakeConfig();
    c.nonce = with_source ? Source : nullptr;
    return c;
  }
  Wire wire;           ///< The wire; the HELLO of the link is queued on q[1].
  Port port;           ///< The transport: connected.
  Link<kLimits> link;  ///< The link under test.
};

TEST(PumpNonce, WithoutASourceNothingIsStartedAndNothingIsMadeUp) {
  One d(false);
  ASSERT_TRUE(d.link.ok());
  EXPECT_ST(d.link.nonce_status(), Ok);  // nothing was refused yet
  for (std::uint64_t now = 1000; now < 1500; now += 50) {
    EXPECT_EQ(d.link.pump(d.port, now), now + 100);  // asks again in 100 ms
    EXPECT_TRUE(d.link.state() == State::Closed);
    EXPECT_ST(d.link.nonce_status(),
              InvalidArgument);  // what tpp_link_conn_step answers a conn with no source
    EXPECT_EQ(d.port.sent, 0);
    EXPECT_TRUE(d.wire.q[1].empty());
  }
}

TEST(PumpNonce, ASourceThatFailsIsIoAndPumpAsksAgainUntilItHasAValue) {
  One d(true);
  g_value = 0;  // the random source of the platform fails
  EXPECT_EQ(d.link.pump(d.port, 1000), 1100U);
  EXPECT_ST(d.link.nonce_status(),
            Io);  // what tpp_link_conn_step answers a source with no value
  EXPECT_TRUE(d.link.state() == State::Closed);
  EXPECT_EQ(d.link.pump(d.port, 1100), 1200U);
  EXPECT_EQ(g_calls, 2);  // asked at every pump, as the conn layer asks at every step
  EXPECT_EQ(d.port.sent, 0);
  g_value = 0x13579BDEU;  // even: it is not touched
  d.link.pump(d.port, 1200);
  EXPECT_ST(d.link.nonce_status(), Ok);
  EXPECT_TRUE(d.link.state() == State::Hello);
  ASSERT_EQ(d.wire.q[1].size(), 1U);
  EXPECT_EQ(HelloNonce(d.wire), 0x13579BDEU);
  EXPECT_EQ(g_calls, 3);
  d.link.pump(d.port, 1201);
  d.link.pump(d.port, 1202);
  EXPECT_EQ(g_calls, 3);  // once for the handshake, not at every pump
}

TEST(PumpNonce, ARefusedStartIsRetriedWhenTheTransportStaysConnectedAndNotWhenItDrops) {
  One d(true);
  g_value = 0;
  d.link.pump(d.port, 1000);
  d.port.up =
      false;  // gone before the source had a value: nothing to start, nothing to end
  g_value = 77;
  d.link.pump(d.port, 1100);
  EXPECT_TRUE(d.link.state() == State::Closed);
  EXPECT_EQ(g_calls, 1);
  d.port.up = true;
  d.link.pump(d.port, 1200);  // a new rising edge
  EXPECT_TRUE(d.link.state() == State::Hello);
  EXPECT_EQ(HelloNonce(d.wire), 77U);
}

}  // namespace
