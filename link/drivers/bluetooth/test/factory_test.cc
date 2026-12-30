// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/factory_test.cc The C factories over the fake stack:
 * what connect starts and owns, what use borrows, and every refusal.
 * @ingroup link_bluetooth */
#include <algorithm>

#include "link/drivers/bluetooth/test/rig.h"
#include "link/tests/support/host.h"

namespace {

using bttest::Rig;

/// The tests of the C factory of the binding.
class Factory : public bttest::BtTest {};

/// True when every byte of c is zero, as a failed factory must leave it.
bool IsZero(const tpp_link_conn& c) {
  const auto* b = reinterpret_cast<const std::uint8_t*>(&c);
  return std::all_of(b, b + sizeof c, [](std::uint8_t x) { return x == 0; });
}

TEST_F(Factory, ConnectRegistersBindsAndStartsTheStackUnderTheName) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  EXPECT_EQ(fake.registers, 1);
  EXPECT_EQ(fake.binds, 1);
  EXPECT_EQ(fake.starts, 1);
  EXPECT_EQ(fake.name, "link-test");
  EXPECT_EQ(fake.encrypted, 0U);
  EXPECT_TRUE(fake.running);
  EXPECT_EQ(fake.preferred_unit, 244U);  // the port offers the central the ATT MTU 247
}

TEST_F(Factory, TheFactsAreAllFourAndTheStatedUnitIsTheLargestOne) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  EXPECT_EQ(r.conn.ops.flags,
            static_cast<std::uint32_t>(TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY |
                                       TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE));
  EXPECT_EQ(r.conn.ops.mtu, 244U);
}

TEST_F(Factory, ARequestedUnitReachesThePortAndTheFacts) {
  Rig r({.max_unit = 100});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  EXPECT_EQ(r.conn.ops.mtu, 100U);
  EXPECT_EQ(fake.preferred_unit, 100U);
}

TEST_F(Factory, UseNeedsARegisteredStackAndTakesOnlyOneConn) {
  tpp_bt_port stack = {};
  Rig r({.use = true});
  const tpp_link_bluetooth_options o = {TPP_LINK_HEAD(tpp_link_bluetooth_options)};
  tpp_test::Block block(tpp_link_bluetooth_memory_size(&r.cfg, &o));
  EXPECT_EQ(
      tpp_link_bluetooth_use(&r.conn, &stack, &o, &r.cfg, block.data(), block.size()),
      TPP_LINK_E_BAD_STATE);  // never registered
  EXPECT_TRUE(IsZero(r.conn));
  EXPECT_EQ(fake.binds, 0);
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Rig second({.use = true});
  EXPECT_EQ(second.Open(), TPP_LINK_E_BAD_STATE);  // taken by another conn
  EXPECT_TRUE(IsZero(second.conn));
  EXPECT_EQ(fake.binds, 1);
  EXPECT_EQ(fake.starts, 0);  // use never starts the stack
}

TEST_F(Factory, ARefusalOfTheStackIsIoWithItsCodeAndLeavesNothingStarted) {
  for (const bool at_start : {false, true}) {
    fake.Reset();
    at_start ? fake.FailStart(true) : fake.FailRegister(true);
    Rig r;
    EXPECT_EQ(r.Open(), TPP_LINK_E_IO);
    EXPECT_EQ(r.os_error, 77);
    EXPECT_TRUE(IsZero(r.conn));
    EXPECT_EQ(fake.binds, fake.unbinds);
    EXPECT_FALSE(fake.running);
    fake.FailStart(false);
    fake.FailRegister(false);
    EXPECT_EQ(r.Open(), TPP_LINK_OK);  // the same memory serves again
  }
}

TEST_F(Factory, AConfigMtuAboveTheLargestUnitIsUnsupported) {
  Rig r({.max_unit = 100, .config_mtu = 101});
  EXPECT_EQ(r.Open(), TPP_LINK_E_UNSUPPORTED);
  EXPECT_TRUE(IsZero(r.conn));
  EXPECT_EQ(fake.starts, 0);
  Rig ok({.max_unit = 100, .config_mtu = 100});
  EXPECT_EQ(ok.Open(), TPP_LINK_OK);
}

TEST_F(Factory, OptionsAreChecked) {
  const struct {
    bttest::Setup c;
    std::int32_t rc;
  } cases[] = {{{.max_unit = 19}, TPP_LINK_E_UNSUPPORTED},
               {{.max_unit = 515}, TPP_LINK_E_UNSUPPORTED},
               {{.slots = 3}, TPP_LINK_E_INVALID_ARGUMENT},
               {{.slots = 65}, TPP_LINK_E_INVALID_ARGUMENT},
               {{.slots = 1}, TPP_LINK_E_INVALID_ARGUMENT},
               {{.max_unit = 514, .slots = 64}, TPP_LINK_OK},
               {{.max_unit = 20, .slots = 2}, TPP_LINK_OK}};
  for (const auto& c : cases) {
    fake.Reset();
    Rig r(c.c);
    EXPECT_EQ(r.Open(), c.rc) << c.c.max_unit << " " << c.c.slots;
    EXPECT_EQ(IsZero(r.conn), c.rc != TPP_LINK_OK);
  }
  Rig r;
  r.opt.struct_size = 8;
  EXPECT_EQ(r.Open(), TPP_LINK_E_ABI_MISMATCH);
  EXPECT_EQ(tpp_link_bluetooth_memory_size(&r.cfg, &r.opt), 0U);
}

TEST_F(Factory, TheNameIsOneToTwentyNineBytes) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  tpp_link_conn_close(&r.conn);
  for (const char* name :
       {static_cast<const char*>(nullptr), "", "0123456789012345678901234567890"}) {
    EXPECT_EQ(tpp_link_bluetooth_connect(&r.conn, name, &r.opt, &r.cfg, r.mem->data(),
                                         r.mem->size()),
              TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_TRUE(IsZero(r.conn));
  }
  EXPECT_EQ(fake.starts, 1);
  EXPECT_EQ(tpp_link_bluetooth_connect(&r.conn, "01234567890123456789012345678", &r.opt,
                                       &r.cfg, r.mem->data(), r.mem->size()),
            TPP_LINK_OK);
  EXPECT_EQ(fake.name.size(), 29U);
}

TEST_F(Factory, MemoryThatIsTooSmallOrNotAlignedIsRefused) {
  Rig r;
  const std::uint32_t need = tpp_link_bluetooth_memory_size(&r.cfg, &r.opt);
  ASSERT_GT(need, tpp_link_conn_memory_size(&r.cfg));
  tpp_test::Block block(need + 8);
  EXPECT_EQ(
      tpp_link_bluetooth_connect(&r.conn, "x", &r.opt, &r.cfg, block.data(), need - 1),
      TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_EQ(
      tpp_link_bluetooth_connect(&r.conn, "x", &r.opt, &r.cfg, block.bytes() + 4, need),
      TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_bluetooth_connect(&r.conn, "x", &r.opt, &r.cfg, nullptr, need),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_TRUE(IsZero(r.conn));
  EXPECT_EQ(fake.starts, 0);
  EXPECT_EQ(tpp_link_bluetooth_connect(&r.conn, "x", &r.opt, &r.cfg, block.data(), need),
            TPP_LINK_OK);
  tpp_link_conn_close(&r.conn);  // before the block goes
}

TEST_F(Factory, TheAttributeTableIsMadeOnceHoweverOftenAConnIsMade) {
  for (int i = 0; i < 3; i++) {
    Rig r;
    ASSERT_EQ(r.Open(), TPP_LINK_OK);
  }
  Rig u({.use = true});
  ASSERT_EQ(u.Open(), TPP_LINK_OK);
  EXPECT_EQ(fake.table_changes, 1);
  EXPECT_EQ(fake.registers, 4);
}

TEST_F(Factory, EncryptedReachesThePortAndUpWaitsForTheReportOfTheSubscription) {
  Rig r({.encrypted = true});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  EXPECT_EQ(fake.encrypted, 1U);
  fake.Connect();
  fake.Mtu(247);
  fake.Subscribe(true);  // the stack holds the CCCD write until the link is encrypted
  fake.Flush();
  EXPECT_EQ(r.Events(), "");
  fake.Pair();
  fake.Flush();
  EXPECT_EQ(r.Events(), "UP:244");
}

TEST_F(Factory, RegisterPassesEncryptedAndUseIgnoresIt) {
  Rig r({.use = true, .encrypted = true});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  EXPECT_EQ(fake.encrypted, 1U);
  EXPECT_EQ(fake.registers, 1);  // use itself does not register
  const tpp_link_bluetooth_options other = {TPP_LINK_HEAD(tpp_link_bluetooth_options)};
  EXPECT_EQ(tpp_link_bluetooth_register(&r.stack, &other),
            TPP_LINK_E_BAD_STATE);  // the table has one setting
}

TEST_F(Factory, ClosingTwiceIsHarmlessAndLeavesNoDescriptorOpen) {
  const int before = host_test::OpenDescriptors();
  {
    Rig r;
    ASSERT_EQ(r.Open(), TPP_LINK_OK);
    EXPECT_GT(host_test::OpenDescriptors(), before);  // the signal of the binding
    tpp_link_conn_close(&r.conn);
    tpp_link_conn_close(&r.conn);
    EXPECT_TRUE(IsZero(r.conn));
  }
  EXPECT_EQ(host_test::OpenDescriptors(), before);
  EXPECT_EQ(fake.stops, 1);
  EXPECT_EQ(fake.unbinds, 1);
}

TEST_F(Factory, ABadConfigurationStartsNothing) {
  Rig r;
  r.cfg.channels = 99;
  EXPECT_EQ(r.Open(), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_TRUE(IsZero(r.conn));
  EXPECT_EQ(fake.registers + fake.binds + fake.starts, 0);
}

}  // namespace
