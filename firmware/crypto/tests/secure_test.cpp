// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/crypto/tests/secure_test.cpp secure_test.cpp: a device whose link is protected (tpp/firmware/crypto/encryption.hpp), with the crypto interface of crypto/src/psa.c, against hosts of every kind. Between them sits a
 * relay, as an attacker near the radio: it sees every unit, keeps what the host sent and can send it again. The tests show that this code does what it should; they do
 * not show that the design of Link's protection is secure. @ingroup fw_crypto */
#include <functional>
#include <vector>

#include "keyed_host.hpp"

namespace tpp_fw_test {
namespace {
namespace fv = fwtest::v1;
using Unit = std::vector<std::uint8_t>;

/// A key that is a pattern of a test and guards nothing.
struct Pattern {
  std::uint8_t bytes[32];
  explicit Pattern(std::uint8_t first) {
    for (std::uint8_t i = 0; i < 32; ++i) {
      bytes[i] = static_cast<std::uint8_t>(first + 3 * i);
    }
  }
};
const Pattern kGood{1}, kOther{2};

/// The protected device, and the relay between its wire and the wire of a host.
struct Device {
  tpp::fw::LinkKey key{.id = 7, .bytes = kGood.bytes};
  tpp::link::memory::Wire<244> near, far;  ///< The device's wire and the host's.
  tpp::link::Storage<Secure(fv::kLimits)> store;
  tpp::fw::Runner runner;
  LampDevice app;
  tpp::link::Connection conn;
  std::vector<Unit> heard;  ///< What the host sent.
  bool pass = true;         ///< The relay carries units.
  std::uint64_t now = 1000;

  bool Start() {
    tpp::fw::sim::reset();
    tpp::link::Config c = fv::LinkConfig();
    c.security = tpp::fw::Encrypted(key);
    if (!app.wire(runner) || !runner.boot(now)) {
      return false;
    }
    auto made = tpp::link::memory::Use(store, near.a(), c);
    if (!made) {
      return false;
    }
    conn = made.value();
    return app.bind(conn, runner).ok() && runner.start(now).ok();
  }
  /// Moves the waiting units of one end to another; keeps them in log when there is one.
  void Carry(tpp::link::memory::End from, tpp::link::memory::End to, std::vector<Unit>* log) {
    tpp_link_transport_ops in{}, out{};
    std::uint8_t unit[244];
    std::uint32_t n = 0;
    if (tpp_host_pair_ops(from.pair, from.index, &in) != TPP_LINK_OK || tpp_host_pair_ops(to.pair, to.index, &out) != TPP_LINK_OK) {
      return;
    }
    while (in.receive(in.user, unit, sizeof unit, &n) == TPP_LINK_OK && n > 0) {
      if (log != nullptr) {
        log->emplace_back(unit, unit + n);
      }
      if (pass) {
        (void)out.send(out.user, unit, n);
      }
    }
  }
  /// Gives the device one unit again.
  void Replay(const Unit& u) {
    tpp_link_transport_ops out{};
    ASSERT_EQ(tpp_host_pair_ops(near.b().pair, near.b().index, &out), TPP_LINK_OK);
    (void)out.send(out.user, u.data(), static_cast<std::uint32_t>(u.size()));
  }
  void Run(std::uint32_t ms, const std::function<void()>& host = [] {}, const std::function<bool()>& done = [] { return false; }) {
    for (std::uint32_t i = 0; i < ms && !done(); ++i, ++now) {
      runner.run_due(now);
      Carry(far.a(), near.b(), &heard);
      Carry(near.b(), far.a(), nullptr);
      host();
    }
  }
  tpp_link_security_counters Counters() const {
    tpp_link_security_counters c{};
    c.struct_size = sizeof c;
    c.abi_version = TPP_LINK_SECURITY_ABI_VERSION;
    (void)tpp_link_get_security_counters(conn->handle(), &c);
    return c;
  }
  bool Lamp() {
    return app.parts.led.is_on();
  }
  bool Open() const {
    return runner.life() == tpp::fw::Life::Running;
  }
};

/// Opens a session with the right key and switches the lamp on.
void LightOn(Device& d, KeyedHost& h) {
  ASSERT_TRUE(h.Start(d.far.b()));
  const auto pump = [&] { h.conn.pump(d.now); };
  d.Run(3000, pump, [&] { return h.opened && d.Open(); });
  ASSERT_TRUE(h.opened && d.Open());
  h.Switch(true, d.now);
  d.Run(1000, pump, [&] { return h.answer.done; });
  ASSERT_TRUE(h.answer.done);
  ASSERT_TRUE(h.answer.status == tpp::link::Rpc::Ok);
  ASSERT_TRUE(d.Lamp());
}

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
  for (const tpp::fw::LinkKey key : {tpp::fw::LinkKey{7, kOther.bytes}, tpp::fw::LinkKey{8, kGood.bytes}, tpp::fw::LinkKey{7, nullptr}}) {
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
