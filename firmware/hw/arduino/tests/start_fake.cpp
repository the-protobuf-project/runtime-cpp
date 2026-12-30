// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/tests/start_fake.cpp The ESP-IDF functions that
 * hw/arduino/start.c and hw/esp-idf/store.c call, answering from the state of
 * start_fake.hpp. @ingroup fw_hw */
#include "start_fake.hpp"

using namespace start_fake;  // NOLINT(google-build-using-namespace): the fakes read and
                             // write that state

extern "C" {
/// Starts NVS: the answer that the test set for the first start, then the one for each
/// later start.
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
const esp_partition_t* esp_partition_find_first(esp_partition_type_t,
                                                esp_partition_subtype_t, const char*) {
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
/// Moves to the next key of kNames; at the end the iterator is null and the answer is the
/// one the test set.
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
FILE* tpp_test_freopen(const char* path, const char*,
                       FILE* stream) {  // start.c is compiled with this name for freopen
  if (std::string_view(path) == "/dev/null") {
    ++s_streams;
  }
  return stream;
}
}
