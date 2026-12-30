// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/hw/arduino/tests/start_fake.hpp The state that the fakes of start_fake.cpp answer from and that start_test.cpp sets, and the start of the core as initArduino plays it. @ingroup fw_hw */
#ifndef FIRMWARE_HW_ARDUINO_TESTS_START_FAKE_HPP_
#define FIRMWARE_HW_ARDUINO_TESTS_START_FAKE_HPP_

#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>
#include "gtest/gtest.h"
#include "idf_fake.h"
#include "tpp/hw_store.h"

/// The hook of hw/arduino/start.c that the core of arduino-esp32 calls before it looks at the store.
extern "C" bool verifyRollbackLater(void);

/// The state of the fakes of NVS, of the ROM and of the log.
namespace start_fake {

inline esp_partition_t s_part;                   ///< the NVS partition that the fake gives
inline bool s_has_partition, s_erased, s_ready;  ///< there is a partition; the core erased it; NVS started
inline int s_first, s_later;                     ///< what NVS answers to the first start of the store and to each later one
inline int s_value, s_writes;                    ///< what a read answers; how many changes reached NVS
inline bool s_uart_open;                         ///< the ROM prints on UART0
inline int s_streams;                            ///< how many of stdout and stderr go to /dev/null
inline vprintf_like_t s_log;                     ///< the printer of the log that the core set
constexpr const char* kNames[] = {"k1999", "x1001", "k1003", "k1002x", "k70000", "k1500", "k2", "k"};  ///< what NVS lists, in no order
inline std::size_t s_listed;                                                                           ///< how many of kNames the list gave
inline int s_list_end = ESP_ERR_NVS_NOT_FOUND;                                                         ///< how the list ends

/// What a core does between app_main and setup(); true when the values are still there.
inline bool core_starts(int first, int later, bool hook = true, bool partition = true) {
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
    EXPECT_FALSE(verifyRollbackLater());  ///< the core then looks at a new image itself, as without us
  }
  const esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    const esp_partition_t* const part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, nullptr);
    if (part != nullptr && !part->readonly) {
      s_erased = true;  ///< esp_partition_erase_range: NOT_ALLOWED when it is read-only
    }
  }
  return !s_erased;
}

/// Reads key 1 of the store; its result code.
inline std::int32_t read() {
  char b[40];
  std::uint32_t len = sizeof b;
  return tpp_hw_store_get(1, b, &len);
}

}  // namespace start_fake

#endif  // FIRMWARE_HW_ARDUINO_TESTS_START_FAKE_HPP_
