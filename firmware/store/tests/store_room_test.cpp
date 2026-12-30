// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/store/tests/store_room_test.cpp store_room_test.cpp: the room that an application leaves for the owner record, the settings and the hold time: on the simulated store, and the numbers of the rule for NVS
 * (hw/esp-idf/store_room.h). This checks numbers on a computer; no NVS ran. @ingroup fw_store */
#include "../hw/esp-idf/store_room.h"

#include "settings_rig.hpp"

using namespace settings_test;
using tpp::fw::ClaimResult;
using tpp::fw::kFirstAppKey;

namespace {
constexpr std::byte kOne{1};  ///< A value of an application.

/// Fills the store with values of an application until one is refused; how many went in.
std::uint32_t Fill(tpp::fw::Store& s) {
  std::uint32_t n = 0;
  while (n < 100 && s.save(kFirstAppKey + n, {&kOne, 1}).ok()) {
    ++n;
  }
  EXPECT_EQ(s.last_error(), tpp::link::Status::WouldBlock);
  return n;
}
/// A program that starts on the flash as it is.
struct Device {
  /// Joins the parts.
  Device() {
    settings.claim_by(claim);
  }
  tpp::fw::Store store;                                                                                   ///< The store.
  tpp::fw::Button button{tpp::fw::Wire{"key", 5, tpp::fw::Role::Input, tpp::fw::Active::Low, 0, false}};  ///< The button.
  tpp::fw::Claim claim{store, button};                                                                    ///< The claim.
  Settings settings{store, kRows};                                                                        ///< The settings.
};
/// Writes the settings and the hold time.
void WriteBoth(Settings& s) {
  EXPECT_TRUE(s.write(kKey, Bytes("hunter2")).ok());
  EXPECT_TRUE(s.write(kSettingClaimHold, Unsigned(2000)).ok());
}

TEST(StoreRoom, AnApplicationThatFillsTheStoreFirstLeavesRoomForTheClaim) {
  sim::reset();
  Device d;
  EXPECT_EQ(Fill(d.store), sim::kStoreValues - TPP_HW_STORE_LIBRARY_VALUES);
  EXPECT_EQ(d.claim.claim(), ClaimResult::Claimed);
  WriteBoth(d.settings);
  const std::byte two{2};
  EXPECT_TRUE(d.store.save(kFirstAppKey, {&two, 1}).ok());  // its own values it may change
  EXPECT_EQ(d.store.save(200, {&two, 1}), tpp::link::Status::WouldBlock);
}

TEST(StoreRoom, TheRoomIsKeptInEveryOrderAndGivenBackAfterAReset) {
  Rig r;  // claimed first
  WriteBoth(r.settings);
  EXPECT_EQ(Fill(r.store), sim::kStoreValues - TPP_HW_STORE_LIBRARY_VALUES);
  EXPECT_TRUE(r.claim.give_up());
  EXPECT_FALSE(r.store.save(200, {&kOne, 1}).ok());  // the place of the next owner
  EXPECT_EQ(r.claim.claim(), ClaimResult::Claimed);
  WriteBoth(r.settings);
}

TEST(StoreRoom, AStoreThatIsFullAlreadyStillStartsAndCanBeUsed) {
  sim::reset();
  sim::store_keep_room(false);  // the older firmware
  Device old;
  EXPECT_EQ(Fill(old.store), sim::kStoreValues);
  sim::store_keep_room(true);
  sim::warm_restart();
  Device d;
  EXPECT_FALSE(d.claim.claimed());
  const std::byte two{2};
  EXPECT_TRUE(d.store.save(kFirstAppKey, {&two, 1}).ok());
  EXPECT_EQ(d.claim.claim(), ClaimResult::NotKept);  // the device runs, and its application can make room
  ASSERT_TRUE(d.store.erase(kFirstAppKey).ok());
  EXPECT_FALSE(d.store.save(kFirstAppKey, {&two, 1}).ok());
  EXPECT_EQ(d.claim.claim(), ClaimResult::Claimed);
}

TEST(StoreRoom, AnOwnedDeviceWithAFullStoreKeepsItsOwner) {
  Rig r;
  sim::store_keep_room(false);
  EXPECT_EQ(Fill(r.store), sim::kStoreValues - 1);
  sim::store_keep_room(true);
  sim::warm_restart();
  Device d;
  EXPECT_TRUE(d.claim.kept());
}

TEST(StoreRoom, AClaimOnAFilledStoreThatIsCutOrFailsCanAlwaysBeMadeAgain) {
  for (int mode = 0; mode < 3; ++mode) {  // the power goes; a call fails; a call fails after its work
    bool came = true;
    for (std::uint32_t at = 0; came; ++at) {
      sim::reset();
      Device first;
      Fill(first.store);
      if (mode == 0) {
        sim::store_cut_after(at);
      } else {
        sim::store_fail_call(at, mode == 2);
      }
      (void)first.claim.claim();
      (void)first.settings.write(kKey, Bytes("hunter2"));
      (void)first.settings.write(kSettingClaimHold, Unsigned(2000));
      came = mode == 0 ? sim::store_cut() : sim::store_call_failed();
      sim::power_loss();
      sim::store_fail_call(UINT32_MAX, false);
      Device d;
      EXPECT_FALSE(d.store.save(200, {&kOne, 1}).ok()) << mode << at;
      const ClaimResult again = d.claim.claim();
      EXPECT_TRUE(again == ClaimResult::Claimed || again == ClaimResult::Already) << mode << at;
      WriteBoth(d.settings);
      ASSERT_LT(at, 400u);
    }
  }
}

TEST(StoreRoom, TheRuleForNvsLeavesAPageWithRoomForEveryRecordOfTheLibrary) {
  constexpr std::uint32_t kFull = 11;  // the entries of a full record, in one piece and with its index, and one more for a cut
  EXPECT_EQ(tpp_idf_store_entries(TPP_HW_STORE_VALUE_MAX), kFull);
  EXPECT_EQ(tpp_idf_store_entries(0), 0u);
  EXPECT_EQ(tpp_idf_store_entries(1), 4u);
  for (std::uint32_t pages = 3; pages <= 64; ++pages) {  // 12 KiB is the least that NVS takes
    const std::uint32_t total = pages * TPP_IDF_NVS_PAGE;
    const std::uint32_t usable = pages - 1;  // one stays free
    std::uint32_t available = usable * TPP_IDF_NVS_PAGE;
    std::uint32_t values = 0;
    for (; tpp_idf_store_room(available, total, TPP_HW_STORE_VALUE_MAX, 0) != 0; available -= kFull) {
      ++values;
    }
    EXPECT_GE(values, 16u) << pages;
    for (std::uint32_t len = 1; len <= TPP_HW_STORE_VALUE_MAX; ++len) {  // smaller values take what is left
      while (tpp_idf_store_room(available, total, len, 0) != 0) {
        available -= tpp_idf_store_entries(len);
      }
    }
    const std::uint32_t library = kFull + 2 * tpp_idf_store_entries(10);  // the settings, the owner, the hold time
    EXPECT_GE((available - library) / usable, 2 * kFull) << pages;        // on average, so in at least one page
  }
}

TEST(StoreRoom, TheRuleForNvsLetsAValueThatDoesNotGrowThrough) {
  EXPECT_EQ(tpp_idf_store_room(0, 756, 40, 0), 0);
  EXPECT_NE(tpp_idf_store_room(0, 756, 40, 40), 0);
  EXPECT_EQ(tpp_idf_store_room(0, 756, 65, 40), 0);
  EXPECT_NE(tpp_idf_store_room(144 + 5, 756, 40, 0), 0);
  EXPECT_EQ(tpp_idf_store_room(144 + 4, 756, 40, 0), 0);
}

}  // namespace
