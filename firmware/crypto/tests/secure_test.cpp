// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/crypto/tests/secure_test.cpp secure_test.cpp: a device whose link is
 * protected (tpp/firmware/crypto/encryption.hpp), with the crypto interface of
 * crypto/src/psa.c, against hosts of every kind. Between them sits a relay, as an
 * attacker near the radio: it sees every unit, keeps what the host sent and can send it
 * again. The tests show that this code does what it should; they do not show that the
 * design of Link's protection is secure. @ingroup fw_crypto */
#include <functional>
#include <vector>

#include "keyed_host.hpp"
#include "secure_test_rig.hpp"

namespace tpp_fw_test {
namespace {
TEST(Secure, TheRightKeyOpensAndCallsWork) {
  Device d;
  ASSERT_TRUE(d.Start());
  KeyedHost h{.key = {.id = 7, .bytes = kGood.bytes}};
  LightOn(d, h);
  int sealed = 0;
  for (const Unit& u : d.heard) {
    sealed += u[0] == 0x30 ? 1 : 0;
  }
  EXPECT_GE(sealed, 1);
  const tpp_link_security_counters c = d.Counters();
  EXPECT_EQ(c.plain + c.no_keys + c.replay + c.auth, 0u);
}

TEST(Secure, AWrongKeyAndAnotherNumberNeverOpen) {
  for (const tpp::fw::LinkKey key :
       {tpp::fw::LinkKey{7, kOther.bytes}, tpp::fw::LinkKey{8, kGood.bytes},
        tpp::fw::LinkKey{7, nullptr}}) {
    Device d;
    ASSERT_TRUE(d.Start());
    KeyedHost h{.key = key};
    ASSERT_TRUE(h.Start(d.far.b()));
    d.Run(20000, [&] {
      h.conn.pump(d.now);
      if (d.now % 100 == 0) {
        h.Switch(true, d.now);
      }
    });
    EXPECT_FALSE(h.opened);
    EXPECT_FALSE(d.Open());
    EXPECT_FALSE(d.Lamp());
    EXPECT_GE(h.refused, 1);
  }
}

TEST(Secure, APlainHostNeverOpens) {
  Device d;
  ASSERT_TRUE(d.Start());
  Host h;
  ASSERT_TRUE(h.Start(d.far.b()));
  d.Run(20000, [&] {
    h.pump(d.now);
    if (d.now % 100 == 0) {
      (void)h.switch_lamp(true, d.now);
    }
  });
  EXPECT_FALSE(h.opened);
  EXPECT_FALSE(d.Open());
  EXPECT_FALSE(d.Lamp());
  EXPECT_FALSE(h.answer.done && h.answer.status == tpp::link::Rpc::Ok);
}

TEST(Secure, ACallThatIsSentAgainInItsSessionDoesNothing) {
  Device d;
  ASSERT_TRUE(d.Start());
  KeyedHost h{.key = {.id = 7, .bytes = kGood.bytes}};
  LightOn(d, h);
  const std::vector<Unit> old = d.heard;
  h.Switch(false, d.now);
  d.Run(1000, [&] { h.conn.pump(d.now); }, [&] { return h.answer.done; });
  ASSERT_FALSE(d.Lamp());
  for (const Unit& u : old) {
    if (u[0] != 0x30) {
      continue;  // the sealed units: the calls are among them
    }
    d.Replay(u);
    d.Run(5, [&] { h.conn.pump(d.now); });
    EXPECT_FALSE(d.Lamp());
  }
  EXPECT_GE(d.Counters().replay, 1u);
  EXPECT_TRUE(d.Open());
}

TEST(Secure, ARecordingOfAnOldSessionOpensNothingOnADeviceThatStartsAgain) {
  std::vector<Unit> old;
  {
    Device d;
    ASSERT_TRUE(d.Start());
    KeyedHost h{.key = {.id = 7, .bytes = kGood.bytes}};
    LightOn(d, h);
    old = d.heard;
  }
  ASSERT_GE(old.size(), 3u);
  Device d;
  ASSERT_TRUE(d.Start());
  for (int round = 0; round < 20; ++round) {
    for (const Unit& u : old) {
      d.Replay(u);
      d.Run(7);
      ASSERT_FALSE(d.Open());
      ASSERT_FALSE(d.Lamp());
    }
  }
}

}  // namespace
}  // namespace tpp_fw_test
