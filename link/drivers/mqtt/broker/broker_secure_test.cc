// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/broker/broker_secure_test.cc A protected session through a
 * real broker (docs/security.md, spec.md 10): the payload of every PUBLISH on the
 * device's leg is sealed, so that the relay between the device and the broker, which
 * keeps every byte that crosses it, never sees a byte of the secret; a session that is
 * not protected, run first as the control, shows it. A build without
 * --//link:security=true runs the control only and says so. @ingroup link_mqtt */
#include <cstring>
#include <string>

#include "link/drivers/mqtt/broker/mqtt_env.hpp"
#include "tpp/link/security.h"
#if TPP_LINK_SECURITY && defined(TPP_MQTT_PROVIDER)
#include "provider.h"
#endif

namespace {

using namespace mqtt_test;

const std::string kSecret = "TOP-SECRET-PAYLOAD-0123456789-ABCDEF";

/// The key of the test and what the protection of one link keeps alive.
struct Protection {
  /// The pre-shared key of both ends; its identifier is 1.
  std::uint8_t key[32];
  /// The scratch of the link (a packet's size less the overhead).
  Bytes scratch = Bytes(1024, 0);
  /// Makes the link l a required side with the key; the code (UNSUPPORTED without the
  /// option).
  std::int32_t On(tpp_link* l) {
#if TPP_LINK_SECURITY && defined(TPP_MQTT_PROVIDER)
    tpp_link_security s = {};
    s.struct_size = sizeof s;
    s.abi_version = TPP_LINK_SECURITY_ABI_VERSION;
    s.crypto = tpp_test_crypto();
    s.user = this;
    s.key_for = [](void* u, std::uint32_t id, std::uint8_t k[32]) -> std::int32_t {
      if (id != 1) {
        return TPP_LINK_E_NOT_FOUND;
      }
      std::memcpy(k, static_cast<Protection*>(u)->key, 32);
      return TPP_LINK_OK;
    };
    s.scratch = scratch.data();
    s.scratch_len = static_cast<std::uint32_t>(scratch.size());
    s.key_id = 1;
    return tpp_link_security_enable(l, &s);
#else
    (void)l;
    return TPP_LINK_E_UNSUPPORTED;
#endif
  }
};

/// Runs one session through a relay: a publish and a call that carry the secret; returns
/// what the relay saw. protect: both ends are protected.
std::string Session(Mq* t, int port, bool protect, bool* delivered) {
  Relay relay(port);
  Device d(Addr(relay.port), "dev-sec", {}, 1);
  Host h(Addr(port), "host-sec", {"dev-sec"}, {});
  Protection a{}, b{};
  for (int i = 0; i < 32; i++) {
    a.key[i] = b.key[i] = static_cast<std::uint8_t>(0x40 + i);
  }
  EXPECT_EQ(d.Start(), 0);
  EXPECT_EQ(h.Start(), 0);
  Peer* p = h.Link("dev-sec");
  EXPECT_NE(p, nullptr);
  if (protect) {
    EXPECT_EQ(a.On(d.app.lk), 0);
    EXPECT_EQ(b.On(p->app.lk), 0);
  }
  auto step = [&] {
    d.Step();
    h.Step();
  };
  EXPECT_TRUE(Until(step, [&] { return d.app.Open() && p->app.Open(); }, 10000));
  const Bytes secret(kSecret.begin(), kSecret.end());
  EXPECT_EQ(d.app.Publish(secret, true), 0);
  EXPECT_TRUE(Until(
      step, [&] { return !p->app.messages.empty() && !d.app.pub_status.empty(); },
      10000));
  EXPECT_EQ(d.app.Call(secret), 0);
  EXPECT_TRUE(Until(step, [&] { return !d.app.call_status.empty(); }, 10000));
  *delivered = !p->app.messages.empty() && p->app.messages[0] == secret &&
               !d.app.answers.empty() && d.app.answers[0] == secret;
  (void)t;
  Until(step, [] { return false; }, 200);
  return relay.Captured();
}

TEST_F(Mq, AnUnprotectedSessionShowsTheSecretOnTheWire) {
  ASSERT_TRUE(StartBroker());
  bool delivered = false;
  const std::string seen = Session(this, port, false, &delivered);
  EXPECT_TRUE(delivered);
  EXPECT_NE(seen.find(kSecret),
            std::string::npos);  // the control: the relay does see what crosses it
  EXPECT_NE(seen.find("tpp/link/dev-sec/from-device"), std::string::npos);
}

TEST_F(Mq, AProtectedSessionShowsNoByteOfTheSecret) {
#if TPP_LINK_SECURITY && defined(TPP_MQTT_PROVIDER)
  ASSERT_TRUE(StartBroker());
  bool delivered = false;
  const std::string seen = Session(this, port, true, &delivered);
  EXPECT_TRUE(delivered);
  EXPECT_GT(seen.size(), 200u);
  EXPECT_NE(
      seen.find("tpp/link/dev-sec/from-device"),
      std::string::npos);  // the topics are the broker's to read: the payloads are not
  for (std::size_t n = 4; n <= kSecret.size();
       n++) {  // no run of the secret, from 4 bytes up, appears (for each start in it)
    for (std::size_t at = 0; at + n <= kSecret.size(); at += 4) {
      EXPECT_EQ(seen.find(kSecret.substr(at, n)), std::string::npos) << at << " " << n;
    }
  }
#else
  std::printf(
      "SKIPPED: the core is built without --//link:security=true, or without the Mbed "
      "TLS folder; the protected session did not run\n");
#endif
}

}  // namespace
