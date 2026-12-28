// hw/arduino/start.c: the core of arduino-esp32 erases a store that NVS refuses, and it must not get to do that. The start of the core is played here as
// initArduino of cores/esp32/esp32-hal-misc.c does it, over a store that answers as nvs_flash of ESP-IDF 6.1.0 does.
#include <cstdio>
#include <string_view>

#include "gtest/gtest.h"
#include "idf_fake.h"

extern "C" bool verifyRollbackLater(void);

namespace {

esp_partition_t s_part;
bool s_has_partition, s_erased, s_ready;
int s_trouble;              // what NVS says about the partition: ESP_OK, NO_FREE_PAGES or NEW_VERSION_FOUND
bool s_uart_open;           // the ROM prints on UART0
int s_streams;              // how many of stdout and stderr go to /dev/null
vprintf_like_t s_log;

// What a core does between app_main and setup(); true when the values are still there.
bool core_starts(int trouble, bool hook, bool partition = true) {
  s_part = {};
  s_has_partition = partition;
  s_erased = s_ready = false;
  s_trouble = trouble;
  s_uart_open = true;
  s_streams = 0;
  s_log = nullptr;
  if (hook) {
    EXPECT_FALSE(verifyRollbackLater());  // the core then looks at a new image itself, as without us
  }
  const esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    const esp_partition_t* const part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, nullptr);
    if (part != nullptr && !part->readonly) s_erased = true;  // esp_partition_erase_range: NOT_ALLOWED when it is read-only
  }
  return !s_erased;
}

}  // namespace

extern "C" {
esp_err_t nvs_flash_init(void) {
  if (s_ready) return ESP_OK;
  const bool refused = s_trouble == ESP_ERR_NVS_NEW_VERSION_FOUND || (s_trouble != ESP_OK && !s_part.readonly);  // nvs_pagemanager.cpp: a read-only one needs no free page
  s_ready = !refused;
  return refused ? s_trouble : ESP_OK;
}
const esp_partition_t* esp_partition_find_first(esp_partition_type_t, esp_partition_subtype_t, const char*) { return s_has_partition ? &s_part : nullptr; }
void esp_rom_install_channel_putc(int channel, void (*putc)(char c)) {
  if (channel == 1) s_uart_open = putc != nullptr;
}
int esp_rom_vprintf(const char*, va_list) { return 0; }
vprintf_like_t esp_log_set_vprintf(vprintf_like_t func) {
  s_log = func;
  return nullptr;
}
FILE* tpp_test_freopen(const char* path, const char*, FILE* stream) {  // start.c is compiled with this name for freopen
  if (std::string_view(path) == "/dev/null") ++s_streams;
  return stream;
}
}

namespace {

TEST(ArduinoStart, TheCoreAloneErasesTheStore) {
  EXPECT_FALSE(core_starts(ESP_ERR_NVS_NO_FREE_PAGES, false));  // the danger is there, so the next test shows something
  EXPECT_FALSE(core_starts(ESP_ERR_NVS_NEW_VERSION_FOUND, false));
}

TEST(ArduinoStart, NothingErasesTheStore) {
  EXPECT_TRUE(core_starts(ESP_ERR_NVS_NO_FREE_PAGES, true));
  EXPECT_TRUE(s_ready);  // and the values can be read
  EXPECT_TRUE(s_part.readonly);
  EXPECT_TRUE(core_starts(ESP_ERR_NVS_NEW_VERSION_FOUND, true));
  EXPECT_FALSE(s_ready);  // store.c answers IO: no owner is not said
}

TEST(ArduinoStart, AGoodStoreStaysWritable) {
  EXPECT_TRUE(core_starts(ESP_OK, true));
  EXPECT_FALSE(s_part.readonly);
  EXPECT_TRUE(core_starts(0x1102, true));  // another error: the core does not erase for it
  EXPECT_FALSE(s_part.readonly);
  EXPECT_TRUE(core_starts(ESP_ERR_NVS_NO_FREE_PAGES, true, false));  // no such partition
}

TEST(ArduinoStart, TheLineOfLinkIsFreeBeforeSetup) {
  EXPECT_TRUE(core_starts(ESP_OK, true));
  EXPECT_FALSE(s_uart_open);
  EXPECT_EQ(s_streams, 2);
  EXPECT_TRUE(s_log == &esp_rom_vprintf);
}

}  // namespace
