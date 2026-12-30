// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/hw/arduino/tests/start_test.cpp hw/arduino/start.c with hw/esp-idf/store.c: the core of arduino-esp32 erases a store that NVS refuses, and it must not get to do that; and a store that did not start
 * cleanly must never say "no value", which the library takes as "no owner". The start of the core is played here as initArduino of cores/esp32/esp32-hal-misc.c does it.
 * The answers of NVS are set by hand, among them the ones that the real sources of ESP-IDF 6.1.0 gave over a full partition after a power cut. @ingroup fw_hw */
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>

#include "gtest/gtest.h"
#include "idf_fake.h"
#include "tpp/hw_store.h"

extern "C" bool verifyRollbackLater(void);

namespace {

esp_partition_t s_part;
bool s_has_partition, s_erased, s_ready;
int s_first, s_later;   // what NVS answers to the first start of the store and to each later one
int s_value, s_writes;  // what a read answers; how many changes reached NVS
bool s_uart_open;       // the ROM prints on UART0
int s_streams;          // how many of stdout and stderr go to /dev/null
vprintf_like_t s_log;
constexpr const char* kNames[] = {"k1999", "x1001", "k1003", "k1002x", "k70000", "k1500", "k2", "k"};  // what NVS lists, in no order
std::size_t s_listed;
int s_list_end = ESP_ERR_NVS_NOT_FOUND;  // how the list ends

// What a core does between app_main and setup(); true when the values are still there.
bool core_starts(int first, int later, bool hook = true, bool partition = true) {
  s_part = {};
  s_has_partition = partition;
  s_erased = s_ready = false;
  s_first = first;
  s_later = later;
  s_value = ESP_OK;
  s_writes = 0;
  s_uart_open = true;
  s_streams = 0;
  s_log = nullptr;
  if (hook) {
    EXPECT_FALSE(verifyRollbackLater());  // the core then looks at a new image itself, as without us
  }
  const esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    const esp_partition_t* const part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, nullptr);
    if (part != nullptr && !part->readonly) {
      s_erased = true;  // esp_partition_erase_range: NOT_ALLOWED when it is read-only
    }
  }
  return !s_erased;
}

/// Reads key 1 of the store; its result code.
std::int32_t read() {
  char b[40];
  std::uint32_t len = sizeof b;
  return tpp_hw_store_get(1, b, &len);
}

}  // namespace

extern "C" {
/// Starts NVS: the answer that the test set for the first start, then the one for each later start.
esp_err_t nvs_flash_init(void) {
  if (s_ready) {
    return ESP_OK;
  }
  const int answer = s_first;
  s_first = s_later;
  s_ready = answer == ESP_OK;
  return answer;
}
/// The NVS partition, or null when the test has none.
const esp_partition_t* esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t, const char*) {
  return s_has_partition ? &s_part : nullptr;
}
/// Opens the store: ESP_OK once NVS has started, else ESP_FAIL.
esp_err_t nvs_open(const char*, nvs_open_mode_t, nvs_handle_t*) {
  return s_ready ? ESP_OK : ESP_FAIL;
}
/// Closes the store: nothing to do.
void nvs_close(nvs_handle_t) {}
/// Reads a value: the answer that the test set.
esp_err_t nvs_get_blob(nvs_handle_t, const char*, void*, size_t*) {
  return s_value;
}
/// Writes a value: counts the change.
esp_err_t nvs_set_blob(nvs_handle_t, const char*, const void*, size_t) {
  return ++s_writes, ESP_OK;
}
/// Erases a key: counts the change.
esp_err_t nvs_erase_key(nvs_handle_t, const char*) {
  return ++s_writes, ESP_OK;
}
/// Commits: always ESP_OK.
esp_err_t nvs_commit(nvs_handle_t) {
  return ESP_OK;
}
/// Starts the list of the keys at the first of kNames.
esp_err_t nvs_entry_find_in_handle(nvs_handle_t, nvs_type_t, nvs_iterator_t* it) {
  s_listed = 0;
  *it = reinterpret_cast<nvs_iterator_t>(&s_listed);
  return nvs_entry_next(it);
}
/// Moves to the next key of kNames; at the end the iterator is null and the answer is the one the test set.
esp_err_t nvs_entry_next(nvs_iterator_t* it) {
  if (++s_listed <= std::size(kNames)) {
    return ESP_OK;
  }
  *it = nullptr;
  return s_list_end;
}
/// Copies the name of the key the iterator is on.
esp_err_t nvs_entry_info(const nvs_iterator_t, nvs_entry_info_t* info) {
  return std::strcpy(info->key, kNames[s_listed - 1]), ESP_OK;
}
/// Releases the iterator, which must be null after the end of the list.
void nvs_release_iterator(nvs_iterator_t it) {
  EXPECT_EQ(it, nullptr);
}
/// The statistics of NVS: 500 entries used of 504.
esp_err_t nvs_get_stats(const char*, nvs_stats_t* stats) {
  return *stats = {500, 504}, ESP_OK;
}
/// Notes whether the ROM prints on UART0 (channel 1).
void esp_rom_install_channel_putc(int channel, void (*putc)(char c)) {
  if (channel == 1) {
    s_uart_open = putc != nullptr;
  }
}
/// Prints nothing.
int esp_rom_vprintf(const char*, va_list) {
  return 0;
}
/// Keeps the printer of the log that the core sets.
vprintf_like_t esp_log_set_vprintf(vprintf_like_t func) {
  s_log = func;
  return nullptr;
}
/// The freopen of start.c: counts the streams sent to /dev/null and gives stream back.
FILE* tpp_test_freopen(const char* path, const char*, FILE* stream) {  // start.c is compiled with this name for freopen
  if (std::string_view(path) == "/dev/null") {
    ++s_streams;
  }
  return stream;
}
}

namespace {

TEST(ArduinoStart, TheCoreAloneErasesTheStore) {
  EXPECT_FALSE(core_starts(ESP_ERR_NVS_NO_FREE_PAGES, ESP_ERR_NVS_NO_FREE_PAGES, false));  // the danger is there, so the next tests show something
  EXPECT_FALSE(core_starts(ESP_ERR_NVS_NEW_VERSION_FOUND, ESP_ERR_NVS_NEW_VERSION_FOUND, false));
}

TEST(ArduinoStart, NothingErasesTheStore) {
  EXPECT_TRUE(core_starts(ESP_ERR_NVS_NO_FREE_PAGES, ESP_ERR_NVS_NO_FREE_PAGES));
  EXPECT_TRUE(core_starts(ESP_ERR_NVS_NEW_VERSION_FOUND, ESP_ERR_NVS_NEW_VERSION_FOUND));
  EXPECT_TRUE(core_starts(ESP_FAIL, ESP_ERR_NVS_NO_FREE_PAGES));   // the first start failed for another reason, and only the core's sees the full store
  EXPECT_TRUE(core_starts(0x101, ESP_ERR_NVS_NEW_VERSION_FOUND));  // no memory
}

TEST(ArduinoStart, AStoreThatDidNotStartCleanlyNeverSaysNoOwner) {
  for (const int first : {ESP_ERR_NVS_NO_FREE_PAGES, ESP_ERR_NVS_NEW_VERSION_FOUND, ESP_FAIL, 0x101, ESP_ERR_NOT_FOUND, ESP_ERR_NVS_NOT_FOUND}) {
    ASSERT_TRUE(core_starts(first, ESP_OK));                   // the start of the core works on the read-only store
    for (const int value : {ESP_ERR_NVS_NOT_FOUND, ESP_OK}) {  // the page of the owner was dropped; or an old value came back
      s_value = value;
      EXPECT_EQ(read(), TPP_LINK_E_IO) << first;
    }
    for (const std::uint32_t key : {1u, static_cast<std::uint32_t>(TPP_HW_STORE_APP_KEY)}) {
      EXPECT_EQ(tpp_hw_store_put(key, "a", 1), TPP_LINK_E_IO);
      EXPECT_EQ(tpp_hw_store_erase(key), TPP_LINK_E_IO);
    }
    EXPECT_EQ(s_writes, 0);
  }
}

TEST(ArduinoStart, AGoodOrANewStoreIsReadAndWritten) {
  ASSERT_TRUE(core_starts(ESP_OK, ESP_OK));  // also after a start that was not clean: only a restart ends that
  EXPECT_FALSE(s_part.readonly);
  EXPECT_EQ(read(), TPP_LINK_OK);
  s_value = ESP_ERR_NVS_NOT_FOUND;  // a new chip
  EXPECT_EQ(read(), TPP_LINK_E_NOT_FOUND);
  EXPECT_EQ(tpp_hw_store_put(1, "a", 1), TPP_LINK_OK);
  EXPECT_EQ(tpp_hw_store_erase(1), TPP_LINK_OK);
  EXPECT_EQ(s_writes, 2);
  EXPECT_TRUE(core_starts(ESP_ERR_NOT_FOUND, ESP_ERR_NOT_FOUND, true, false));  // no such partition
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
