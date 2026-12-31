// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/grant/tests/grants_test.cpp grants_test.cpp: the kept grant: kept and
 * read again at start, replaced, removed, the write budget, a store that refuses, a grant
 * that no longer verifies, and the chip's id.
 * @ingroup fw_grant */
#include <gtest/gtest.h>

#include <cstdint>

#include "grant_rig.hpp"
#include "tpp/firmware/grant/grants.hpp"
#include "tpp/hw_sim.hpp"
#include "tpp/hw_sim_store.hpp"

using grant_test::Make;
using grant_test::Self;
using tpp::fw::Grants;
using tpp::fw::kWritesAtOnce;
using tpp::fw::Store;
using tpp::fw::WriteBudget;
using tpp::link::Rpc;
namespace sim = tpp::fw::sim;

namespace {

/// Grants over store and budget, with the tests' device. @param store the store
/// @param budget the budget @return the grants, started
Grants Started(Store& store, WriteBudget& budget) {
  auto made = Grants::make(store, budget, Self());
  EXPECT_TRUE(made.ok());
  Grants g = made.value();
  g.start();
  return g;
}

TEST(Grants, NoSignatureCheckIsRefused) {
  sim::reset();
  Store store;
  WriteBudget budget;
  tpp::fw::GrantSelf none = Self();
  none.verify = nullptr;
  EXPECT_EQ(Grants::make(store, budget, none).status(),
            tpp::link::Status::InvalidArgument);
}

TEST(Grants, AGrantIsKeptAndReadAgainAfterARestart) {
  sim::reset();
  Store store;
  WriteBudget budget;
  Grants g = Started(store, budget);
  EXPECT_FALSE(g.held());
  EXPECT_EQ(g.features(), 0u);
  EXPECT_EQ(g.create(Make(1, 0b101)).answer, Rpc::Ok);
  EXPECT_EQ(g.features(), 0b101u);
  sim::warm_restart();
  Store again;
  Grants later = Started(again, budget);
  EXPECT_TRUE(later.held());
  EXPECT_EQ(later.features(), 0b101u);
  EXPECT_EQ(tpp::fw::DecodeGrant(later.bytes()).serial, 1u);
}

TEST(Grants, TheSameGrantWritesNothingAndARefusedOneChangesNothing) {
  sim::reset();
  Store store;
  WriteBudget budget;
  Grants g = Started(store, budget);
  ASSERT_EQ(g.create(Make(2, 1)).answer, Rpc::Ok);
  EXPECT_TRUE(g.create(Make(2, 1)).same);
  EXPECT_TRUE(budget.take(kWritesAtOnce - 1));  // only one write was taken
  EXPECT_STREQ(g.create(Make(1, 7)).reason, "grant older");
  EXPECT_EQ(g.features(), 1u);
}

TEST(Grants, ASpentBudgetAndARefusingStoreKeepTheGrantBefore) {
  sim::reset();
  Store store;
  WriteBudget budget;
  Grants g = Started(store, budget);
  ASSERT_EQ(g.create(Make(1, 1)).answer, Rpc::Ok);
  ASSERT_TRUE(budget.take(kWritesAtOnce - 1));
  const auto spent = g.create(Make(2, 3));
  EXPECT_EQ(spent.answer, Rpc::ResourceExhausted);
  EXPECT_STREQ(spent.reason, "too often");
  budget.clock(0);
  budget.clock(tpp::fw::kWriteEveryMs);
  sim::store_refuse(TPP_LINK_E_IO);
  const auto refused = g.create(Make(2, 3));
  EXPECT_EQ(refused.answer, Rpc::Unavailable);
  EXPECT_STREQ(refused.reason, "store");
  EXPECT_EQ(g.features(), 1u);
  sim::store_refuse(TPP_LINK_OK);
  EXPECT_EQ(g.create(Make(2, 3)).answer, Rpc::Ok);  // the refused write was given back
}

TEST(Grants, RemoveTakesEveryFeatureAway) {
  sim::reset();
  Store store;
  WriteBudget budget;
  Grants g = Started(store, budget);
  EXPECT_EQ(g.remove().answer, Rpc::Ok);  // none: nothing to do
  ASSERT_EQ(g.create(Make(1, 1)).answer, Rpc::Ok);
  EXPECT_EQ(g.remove().answer, Rpc::Ok);
  EXPECT_EQ(g.features(), 0u);
  Store again;
  EXPECT_FALSE(Started(again, budget).held());
}

TEST(Grants, AKeptGrantForAnotherIdGrantsNothingAndStays) {
  sim::reset();
  Store store;
  WriteBudget budget;
  Grants g = Started(store, budget);
  ASSERT_EQ(g.create(Make(1, 1)).answer, Rpc::Ok);
  sim::set_device_id({0x02, 0x99});
  Grants other = Started(store, budget);
  EXPECT_FALSE(other.held());
  EXPECT_EQ(other.features(), 0u);
  EXPECT_TRUE(store.holds(tpp::fw::kKeyGrant));
  sim::set_device_id(sim::kTestDeviceId);
}

TEST(Grants, TheChipIdIsTheSameAfterAResetAndCanFail) {
  sim::reset();
  sim::DeviceId id{};
  ASSERT_EQ(tpp_hw_device_id(id.data()), TPP_LINK_OK);
  EXPECT_EQ(id, sim::kTestDeviceId);
  sim::power_loss();
  ASSERT_EQ(tpp_hw_device_id(id.data()), TPP_LINK_OK);
  EXPECT_EQ(id, sim::kTestDeviceId);
  sim::break_device_id(true);
  EXPECT_EQ(tpp_hw_device_id(id.data()), TPP_LINK_E_IO);
  EXPECT_EQ(id, sim::DeviceId{});
  sim::break_device_id(false);
}

}  // namespace
