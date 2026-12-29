# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The updates adaptor for Zephyr with MCUboot as a library (NOT RUN: never built with west; only syntax-checked with stand-ins, see ../README.md). The module is this
# folder: in the application's CMakeLists.txt, or in ZEPHYR_EXTRA_MODULES, and CONFIG_TPP_UPDATES=y (Kconfig). The library holds the C core of updates (updates/src) and the four
# files of the adaptor. The product's key table is checked by adaptors/check_keys.sh (tpp_updates_check_keys of updates/CMakeLists.txt, or by hand).
if(CONFIG_TPP_UPDATES)
  get_filename_component(tpp_updates_dir "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
  file(GLOB tpp_updates_core CONFIGURE_DEPENDS "${tpp_updates_dir}/src/*.c")
  zephyr_library_named(tpp_updates)
  zephyr_library_sources(${tpp_updates_core} boot.c slot.c store.c misc.c)
  zephyr_include_directories("${tpp_updates_dir}/include" "${CMAKE_CURRENT_LIST_DIR}")
  target_include_directories(tpp_updates PRIVATE "${tpp_updates_dir}/src")
  zephyr_library_compile_definitions_ifdef(CONFIG_TPP_UPDATES_TRIAL TPP_UPDATES_ZEPHYR_TRIAL=1)
endif()
