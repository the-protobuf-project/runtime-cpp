// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/app_c_settings_test.cpp app_c_settings_test.cpp: the settings
 * of the C interface (tpp/firmware/app/app.h) over the real settings and the simulated
 * store: the defaults, a new value, every type, a secret, the longest bytes, and NULL and
 * empty handles. @ingroup fw_app */
#include "app_c_settings_owner.h"
#include "settings_rig.hpp"
#include "tpp/firmware/app/app_c.hpp"

using namespace settings_test;

namespace {
/// The C handles on the settings of the rig.
reader ReaderOf(Rig& r) {
  using namespace tpp::fw;
  return {CNumber(r.settings, kLevel),
          CNumber(r.settings, kLimit),
          CFlag(r.settings, kOn),
          CBytes(r.settings, kKey),
          0,
          0};
}

TEST(AppCSettings, CCodeReadsTheDefaultsAndThenWhatWasWritten) {
  Rig r;
  reader c = ReaderOf(r);
  reader_read(&c);
  EXPECT_EQ(c.sum, 5);  // 10 - 5
  EXPECT_EQ(c.key_sum, 0u);
  ASSERT_TRUE(r.settings.write(kLimit, Unsigned(4294967295)).ok());
  ASSERT_TRUE(r.settings.write(kLevel, Signed(-100)).ok());
  ASSERT_TRUE(r.settings.write(kKey, Bytes("abcd")).ok());
  reader_read(&c);
  EXPECT_EQ(c.sum, 4294967195);
  EXPECT_EQ(c.key_sum, 97u + 98u + 99u + 100u);  // the program has the secret
  ASSERT_TRUE(r.settings.write(kOn, Flag(false)).ok());
  reader_read(&c);
  EXPECT_EQ(c.sum, 0);
  ASSERT_TRUE(r.settings.reset().ok());
  reader_read(&c);
  EXPECT_EQ(c.sum, 5);
}

TEST(AppCSettings, TheLongestBytesFitAndTheHoldTimeOfTheClaimIsANumber) {
  Rig r;
  ASSERT_TRUE(r.settings.write(kKey, Bytes("0123456789abcdef")).ok());
  const tpp_fw_bytes_setting key = tpp::fw::CBytes(r.settings, kKey);
  const tpp_fw_setting_bytes got = tpp_fw_bytes_setting_get(&key);
  ASSERT_EQ(got.size, static_cast<std::uint32_t>(TPP_FW_SETTING_MAX_BYTES));
  EXPECT_EQ(std::memcmp(got.bytes, "0123456789abcdef", 16), 0);
  const tpp_fw_number_setting hold = tpp::fw::CNumber(r.settings, kSettingClaimHold);
  EXPECT_EQ(tpp_fw_number_setting_get(&hold), 5000);
}

TEST(AppCSettings, NullAndEmptyHandlesGiveNothing) {
  const tpp_fw_number_setting no_number{};
  const tpp_fw_flag_setting no_flag{};
  const tpp_fw_bytes_setting no_bytes{};
  EXPECT_EQ(tpp_fw_number_setting_get(nullptr), 0);
  EXPECT_EQ(tpp_fw_number_setting_get(&no_number), 0);
  EXPECT_FALSE(tpp_fw_flag_setting_get(nullptr));
  EXPECT_FALSE(tpp_fw_flag_setting_get(&no_flag));
  EXPECT_EQ(tpp_fw_bytes_setting_get(nullptr).size, 0u);
  EXPECT_EQ(tpp_fw_bytes_setting_get(&no_bytes).size, 0u);
}

}  // namespace
