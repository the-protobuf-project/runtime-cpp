// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/rig.h What the tests of the Bluetooth binding share:
 * a fixture that resets the fake stack, and a rig that makes a conn over it (connect or
 * use) and reads its events and units the way the conn layer does.
 * @ingroup link_bluetooth */
#ifndef TPP_LINK_BLUETOOTH_TEST_RIG_H_
#define TPP_LINK_BLUETOOTH_TEST_RIG_H_

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/drivers/bluetooth/connect.h"
#include "link/drivers/bluetooth/hooks.h"
#include "link/drivers/bluetooth/test/fake.h"
#include "link/tests/support/support.h"

namespace bttest {

/// The byte string of the fake.
using btfake::Bytes;
/// The fake stack.
using btfake::Stack;

/// A unit of n bytes that starts with its number.
inline Bytes Unit(std::size_t n, std::uint8_t tag = 1) {
  Bytes b(n, static_cast<std::uint8_t>(tag * 7U));
  if (n != 0) {
    b[0] = tag;
  }
  return b;
}

/// Every test starts with a stack that has done nothing, and leaves one.
class BtTest : public ::testing::Test {
 protected:
  /// Resets the fake stack.
  BtTest() : fake(Stack::Get()) {
    fake.Reset();
  }
  /// Resets it again.
  ~BtTest() override {
    fake.Reset();
  }
  /// The central arrives and subscribes, with an ATT MTU (0: it does not ask for one),
  /// and the records are in the queue when this returns.
  void Arrive(int att = 247, bool subscribe = true) {
    fake.Connect();
    if (att != 0) {
      fake.Mtu(att);
    }
    if (subscribe) {
      fake.Subscribe(true);
    }
    fake.Flush();
  }
  /// The fake stack.
  Stack& fake;
};

/// What a rig makes: use (the application registered the service) or connect.
struct Setup {
  /// use a stack that the rig registered, instead of connect
  bool use = false;
  std::uint32_t max_unit = 0;  ///< options.max_unit
  std::uint32_t slots = 0;     ///< options.queue_slots
  /// Require an encrypted link.
  bool encrypted = false;
  /// The config.mtu of the link.
  std::uint32_t config_mtu = 20;
};

/// A nonce source that counts.
inline std::uint32_t CountingNonce(void*) {
  static std::uint32_t n = 100;
  return ++n;
}

/// A conn over the fake stack.
class Rig {
 public:
  /// Prepares the configuration and the options of the setup.
  explicit Rig(Setup s = {}) : setup_(s) {
    cfg = tpp_test::Config();
    cfg.mtu = s.config_mtu;
    cfg.nonce = CountingNonce;
    opt = {TPP_LINK_HEAD(tpp_link_bluetooth_options), .max_unit = s.max_unit,
           .queue_slots = s.slots, .encrypted = s.encrypted ? 1U : 0U,
           .os_error = &os_error};
  }
  /// Closes the conn.
  ~Rig() {
    tpp_link_conn_close(&conn);
  }
  /// Not copyable.
  Rig(const Rig&) = delete;
  /// Not assignable.
  Rig& operator=(const Rig&) = delete;
  /// Makes the conn; the result of the factory.
  std::int32_t Open() {
    mem = std::make_unique<tpp_test::Block>(tpp_link_bluetooth_memory_size(&cfg, &opt));
    if (setup_.use) {
      const std::int32_t rc = tpp_link_bluetooth_register(&stack, &opt);
      if (rc != TPP_LINK_OK) {
        return rc;
      }
      return tpp_link_bluetooth_use(&conn, &stack, &opt, &cfg, mem->data(), mem->size());
    }
    return tpp_link_bluetooth_connect(&conn, "link-test", &opt, &cfg, mem->data(),
                                      mem->size());
  }
  /// The next event of the hook as text (UP:244, UNIT:100, DOWN), "" when there is none.
  std::string One() {
    tpp_link_conn_event e = {};
    if (tpp_bt_events(conn.slot.bytes, &e) != 1) {
      return "";
    }
    return e.kind == TPP_LINK_CONN_UP     ? "UP:" + std::to_string(e.unit)
           : e.kind == TPP_LINK_CONN_UNIT ? "UNIT:" + std::to_string(e.unit)
                                          : "DOWN";
  }
  /// The events of the hook until it has none, separated by a space.
  std::string Events() {
    std::string out;
    for (std::string e = One(); !e.empty(); e = One()) {
      out += (out.empty() ? "" : " ") + e;
    }
    return out;
  }
  /// The units that receive gives until it gives none (it stops at an event).
  std::vector<Bytes> Units(std::uint32_t cap = 600) {
    std::vector<Bytes> out;
    Bytes buf(cap);
    for (std::uint32_t n = 1; n != 0;) {
      n = 0;
      if (conn.ops.receive(conn.ops.user, buf.data(), cap, &n) == TPP_LINK_OK && n != 0) {
        out.emplace_back(buf.begin(), buf.begin() + n);
      }
    }
    return out;
  }
  /// Offers a unit to the send of the conn: the answer.
  std::int32_t Send(const Bytes& u) {
    return conn.ops.send(conn.ops.user, u.data(), static_cast<std::uint32_t>(u.size()));
  }

  /// The configuration of the link.
  tpp_link_config cfg = {};
  /// The options of the binding.
  tpp_link_bluetooth_options opt = {};
  /// The conn.
  tpp_link_conn conn = {};
  /// The stack that use borrows.
  tpp_bt_port stack = {};
  /// The code of the stack that a failure left.
  int os_error = 0;
  /// The memory of the conn.
  std::unique_ptr<tpp_test::Block> mem;

 private:
  /// What was asked for.
  Setup setup_;
};

}  // namespace bttest

#endif  // TPP_LINK_BLUETOOTH_TEST_RIG_H_
