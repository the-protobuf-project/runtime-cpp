// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/api/security_test.cc Link security in the C++ layer
 * (Config::security, Limits::secure, docs/security.md): two protected links over the
 * in-memory pair and the host test provider. A link that is asked to protect its session
 * never runs unprotected: it is not initialised when the request is incomplete, it never
 * opens against a wrong key or an unprotected peer, and it never sends a packet plain
 * when it cannot seal it. These are tests of the code; they do not show that the design
 * is secure. @ingroup link_tests */
#include <algorithm>
#include <cstring>

#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/cpp/rig/security_rig.hpp"
#include "provider.h"

namespace tpp_test {
namespace {

TEST(Security, TwoProtectedLinksOpenAndNothingAppliesTravelsPlain) {
  Keys ka = MakeKeys(1), kb = ka;
  std::vector<std::vector<std::uint8_t>> wire;
  Pair<kSec> p(Secured(ka), Secured(kb), 244);
  p.pa.log = p.pb.log = &wire;
  ASSERT_TRUE(p.a.ok() && p.b.ok());
  std::vector<std::uint32_t> got;
  ASSERT_TRUE(p.b.on(kNews, [&got](const Blob& b) -> Status {
    got.push_back(b.n);
    return Status::Ok;
  }));
  ASSERT_TRUE(p.Open());
  Blob v;
  v.n = 16;
  std::memset(v.data, 0xA7, v.n);  // a pattern that must not be on the wire
  ASSERT_TRUE(p.a.publish(kNews, v, p.now));
  p.Run(50);
  ASSERT_EQ(got.size(), 1u);
  EXPECT_EQ(got[0], 16u);
  EXPECT_EQ(Leaks(wire), 0);
  const std::vector<std::uint8_t> pat(16, 0xA7);
  for (const auto& u : wire) {
    EXPECT_TRUE(std::search(u.begin(), u.end(), pat.begin(), pat.end()) == u.end());
  }
  tpp_link_security_counters c{.struct_size = sizeof c,
                               .abi_version = TPP_LINK_SECURITY_ABI_VERSION};
  ASSERT_EQ(tpp_link_get_security_counters(p.a.handle(), &c), TPP_LINK_OK);
  EXPECT_EQ(c.plain + c.no_keys + c.replay + c.auth, 0u);
}

TEST(Security, AWrongKeyNeverOpensAndBothSidesAreToldAuth) {
  Keys ka = MakeKeys(1), kb = MakeKeys(2);
  Pair<kSec> p(Secured(ka), Secured(kb), 244);
  Seen ea, eb;
  Watch(p, ea, eb);
  p.Run(400);
  EXPECT_FALSE(p.a.state() == State::Open || p.b.state() == State::Open);
  EXPECT_EQ(ea.count(Ev::SecurityRefused, static_cast<std::int32_t>(Refusal::Auth)), 1);
  EXPECT_EQ(eb.count(Ev::SecurityRefused, static_cast<std::int32_t>(Refusal::Auth)), 1);
  EXPECT_EQ(ea.count(Ev::Open) + eb.count(Ev::Open), 0);
}

TEST(Security, AProtectedLinkNeverOpensAgainstAnUnprotectedPeer) {
  Keys ka = MakeKeys(1);
  Pair<kSec, kPlain> p(Secured(ka), MakeConfig(), 244);
  Seen ea, eb;
  Watch(p, ea, eb);
  std::vector<std::vector<std::uint8_t>> wire;
  p.pa.log = &wire;
  p.Run(400);
  EXPECT_FALSE(p.a.state() == State::Open || p.b.state() == State::Open);
  EXPECT_GE(ea.count(Ev::SecurityDiffers), 1);
  EXPECT_EQ(eb.count(Ev::SecurityDiffers) + eb.count(Ev::SecurityRefused), 0);
  EXPECT_EQ(Leaks(wire), 0);
}

TEST(Security, TheRefusalsAreCppValues) {
  Keys ka = MakeKeys(1), kb = ka;
  kb.has = false;  // B has the larger nonce here: it is the initiator, and it has no key
                   // for its own key_id
  Pair<kSec> p(Secured(ka), Secured(kb), 244);
  Seen ea, eb;
  Watch(p, ea, eb);
  p.Run(100);
  ASSERT_EQ(eb.count(Ev::SecurityRefused), 1);
  const auto at = std::find_if(eb.ev.begin(), eb.ev.end(), [](const Event& e) {
    return e.code == Ev::SecurityRefused;
  });
  EXPECT_TRUE(at->refusal() == Refusal::UnknownId);
  Keys kc = MakeKeys(1), kd = kc;
  Pair<kSec> low(Secured(kc), Secured(kd),
                 40);  // a unit of 40 bytes is below the floor of 41
  Seen ec, ed;
  Watch(low, ec, ed);
  low.Run(100);
  EXPECT_EQ(ec.count(Ev::SecurityRefused, static_cast<std::int32_t>(Refusal::TooLarge)),
            1);
  EXPECT_EQ(ed.count(Ev::SecurityRefused, static_cast<std::int32_t>(Refusal::TooLarge)),
            1);
  EXPECT_FALSE(low.a.state() == State::Open);
}

TEST(Security, ARequestThatCannotBeKeptIsNotAnUnprotectedLink) {
  Keys k = MakeKeys(1);
  Wire w;
  Port port(w, 0, 244);
  const Facts f = port.facts();
  Link<kSec> no_crypto(MakeConfig(), f);  // Limits::secure and nothing to protect with
  EXPECT_FALSE(no_crypto.ok());
  Link<kPlain> no_room(Secured(k), f);  // a crypto interface and no buffer for it
  EXPECT_FALSE(no_room.ok());
  Config bad = Secured(k);
  bad.security.key_for = nullptr;
  Link<kSec> no_keys(bad, f);
  EXPECT_FALSE(no_keys.ok());
  bad = Secured(k);
  bad.security.key_id = 256;
  Link<kSec> big_id(bad, f);
  EXPECT_FALSE(big_id.ok());
  tpp_link_crypto half = *tpp_test_crypto();
  half.open = nullptr;
  Link<kSec> half_crypto(Secured(k, &half), f);
  EXPECT_FALSE(half_crypto.ok());
  for (Link<kSec>* l : {&no_crypto, &no_keys, &big_id, &half_crypto}) {
    EXPECT_FALSE(l->up(0x77, 1000).ok());  // no session: every call is refused
    EXPECT_TRUE(l->state() == State::Closed);
  }
  Keys ka = MakeKeys(1);  // and a peer of a link that did not start never opens
  Pair<kSec> p(Secured(ka), bad, 244);
  p.Run(300);
  EXPECT_FALSE(p.a.state() == State::Open);
  EXPECT_TRUE(Link<kSec>(Secured(k), f).ok());
}

TEST(Security, AFailedSealLosesTheSessionWithCauseSecurityAndSendsNothingPlain) {
  Keys ka = MakeKeys(1), kb = ka;
  tpp_link_crypto lib = *tpp_test_crypto();
  lib.seal = &Seal;
  std::vector<std::vector<std::uint8_t>> wire;
  Pair<kSec> p(Secured(ka, &lib), Secured(kb), 244);
  p.pa.log = p.pb.log = &wire;
  Seen ea, eb;
  Watch(p, ea, eb);
  g_seal_fails = false;
  ASSERT_TRUE(p.Open());
  const std::size_t before = wire.size();
  g_seal_fails = true;
  Blob v;
  v.n = 4;
  (void)p.a.publish(kNews, v, p.now);
  p.Run(30);
  g_seal_fails = false;
  ASSERT_EQ(ea.count(Ev::Lost), 1);
  const auto at = std::find_if(ea.ev.begin(), ea.ev.end(),
                               [](const Event& e) { return e.code == Ev::Lost; });
  EXPECT_TRUE(at->lost() == Lost::Security);
  EXPECT_FALSE(p.a.state() == State::Open);
  EXPECT_EQ(Leaks(wire), 0);
  EXPECT_GE(wire.size(), before);
}

}  // namespace
}  // namespace tpp_test
