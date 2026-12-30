// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/tests/start_test.cpp hw/arduino/start.c with
 * hw/esp-idf/store.c: the core of arduino-esp32 erases a store that NVS refuses, and it
 * must not get to do that; and a store that did not start cleanly must never say "no
 * value", which the library takes as "no owner". The start of the core is played here as
 * initArduino of cores/esp32/esp32-hal-misc.c does it. The answers of NVS are set by
 * hand, among them the ones that the real sources of ESP-IDF 6.1.0 gave over a full
 * partition after a power cut. @ingroup fw_hw */
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>

#include "gtest/gtest.h"
#include "idf_fake.h"
#include "tpp/hw_store.h"

#include "start_fake.hpp"

using namespace start_fake;  // NOLINT(google-build-using-namespace): the tests set the
                             // state of the fakes

namespace {

TEST(ArduinoStart, TheCoreAloneErasesTheStore) {
  EXPECT_FALSE(
      core_starts(ESP_ERR_NVS_NO_FREE_PAGES, ESP_ERR_NVS_NO_FREE_PAGES,
                  false));  // the danger is there, so the next tests show something
  EXPECT_FALSE(
      core_starts(ESP_ERR_NVS_NEW_VERSION_FOUND, ESP_ERR_NVS_NEW_VERSION_FOUND, false));
}

TEST(ArduinoStart, NothingErasesTheStore) {
  EXPECT_TRUE(core_starts(ESP_ERR_NVS_NO_FREE_PAGES, ESP_ERR_NVS_NO_FREE_PAGES));
  EXPECT_TRUE(core_starts(ESP_ERR_NVS_NEW_VERSION_FOUND, ESP_ERR_NVS_NEW_VERSION_FOUND));
  EXPECT_TRUE(core_starts(
      ESP_FAIL,
      ESP_ERR_NVS_NO_FREE_PAGES));  // the first start failed for another reason, and only
                                    // the core's sees the full store
  EXPECT_TRUE(core_starts(0x101, ESP_ERR_NVS_NEW_VERSION_FOUND));  // no memory
}

TEST(ArduinoStart, AStoreThatDidNotStartCleanlyNeverSaysNoOwner) {
  for (const int first : {ESP_ERR_NVS_NO_FREE_PAGES, ESP_ERR_NVS_NEW_VERSION_FOUND,
                          ESP_FAIL, 0x101, ESP_ERR_NOT_FOUND, ESP_ERR_NVS_NOT_FOUND}) {
    ASSERT_TRUE(core_starts(
        first, ESP_OK));  // the start of the core works on the read-only store
    for (const int value :
         {ESP_ERR_NVS_NOT_FOUND,
          ESP_OK}) {  // the page of the owner was dropped; or an old value came back
      s_value = value;
      EXPECT_EQ(read(), TPP_LINK_E_IO) << first;
    }
    for (const std::uint32_t key :
         {1u, static_cast<std::uint32_t>(TPP_HW_STORE_APP_KEY)}) {
      EXPECT_EQ(tpp_hw_store_put(key, "a", 1), TPP_LINK_E_IO);
      EXPECT_EQ(tpp_hw_store_erase(key), TPP_LINK_E_IO);
    }
    EXPECT_EQ(s_writes, 0);
  }
}

TEST(ArduinoStart, AGoodOrANewStoreIsReadAndWritten) {
  ASSERT_TRUE(core_starts(
      ESP_OK,
      ESP_OK));  // also after a start that was not clean: only a restart ends that
  EXPECT_FALSE(s_part.readonly);
  EXPECT_EQ(read(), TPP_LINK_OK);
  s_value = ESP_ERR_NVS_NOT_FOUND;  // a new chip
  EXPECT_EQ(read(), TPP_LINK_E_NOT_FOUND);
  EXPECT_EQ(tpp_hw_store_put(1, "a", 1), TPP_LINK_OK);
  EXPECT_EQ(tpp_hw_store_erase(1), TPP_LINK_OK);
  EXPECT_EQ(s_writes, 2);
  EXPECT_TRUE(core_starts(ESP_ERR_NOT_FOUND, ESP_ERR_NOT_FOUND, true,
                          false));  // no such partition
  EXPECT_LT(read(), 0);
}

TEST(ArduinoStart, TheSmallestKeyOfARangeIsFoundInTheListOfNvs) {
  ASSERT_TRUE(core_starts(ESP_OK, ESP_OK));
  std::uint32_t key = 0;
  EXPECT_EQ(tpp_hw_store_next(1000, 1999, &key), TPP_LINK_OK);
  EXPECT_EQ(key, 1003u);
  EXPECT_EQ(tpp_hw_store_next(1501, 65535, &key), TPP_LINK_OK);
  EXPECT_EQ(key, 1999u);
  EXPECT_EQ(tpp_hw_store_next(1004, 1499, &key), TPP_LINK_E_NOT_FOUND);
  EXPECT_EQ(tpp_hw_store_next(2, 1, &key), TPP_LINK_E_INVALID_ARGUMENT);
  s_list_end = ESP_FAIL;
  EXPECT_EQ(tpp_hw_store_next(1000, 1999, &key), TPP_LINK_E_IO);
  s_list_end = ESP_ERR_NVS_NOT_FOUND;
  ASSERT_TRUE(core_starts(ESP_FAIL, ESP_OK));
  EXPECT_EQ(tpp_hw_store_next(1000, 1999, &key), TPP_LINK_E_IO);
}

TEST(ArduinoStart, TheLineOfLinkIsFreeBeforeSetup) {
  EXPECT_TRUE(core_starts(ESP_OK, ESP_OK));
  EXPECT_FALSE(s_uart_open);
  EXPECT_EQ(s_streams, 2);
  EXPECT_TRUE(s_log == &esp_rom_vprintf);
}

}  // namespace
