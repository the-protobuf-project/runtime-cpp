# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The updates adaptor for ESP-IDF 6 as a component (NOT RUN: it was never built by idf.py; it was only syntax-checked, see ../README.md). Add the folder with
#   list(APPEND EXTRA_COMPONENT_DIRS <repository>/updates/adaptors/esp-idf)
# and require "tpp_updates". The component holds the C core of updates (updates/src) and the four files of the adaptor. A trial boot needs the bootloader option
# CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE (plan.md, Q14): without it the adaptor reports no trial boot. The product's key table is checked by adaptors/check_keys.sh:
#   tpp_updates_check_keys(${COMPONENT_LIB} <the file with the TPP_UPDATES_KEY rows>)   (defined in updates/CMakeLists.txt when that is added; otherwise run the script by hand)
get_filename_component(tpp_updates_dir "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
file(GLOB tpp_updates_core CONFIGURE_DEPENDS "${tpp_updates_dir}/src/*.c")
idf_component_register(
  SRCS ${tpp_updates_core} boot.c slot.c store.c misc.c
  INCLUDE_DIRS "${tpp_updates_dir}/include" "${CMAKE_CURRENT_LIST_DIR}"
  PRIV_INCLUDE_DIRS "${tpp_updates_dir}/src"
  REQUIRES app_update nvs_flash esp_partition esp_timer mbedtls
  PRIV_REQUIRES esp_system bootloader_support esp_app_format)
