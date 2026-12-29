# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The NimBLE port of the Bluetooth driver (api.md section 7.1), for the board host: only its pure parts (layout.h) are built, and tested, on a computer. The sources that
# call NimBLE (port.c, services.c, events.c, start.c, notify.c) are built by ESP-IDF's own CMake, in the component of a board. Added from link/platforms/CMakeLists.txt,
# after the board file, with: add_subdirectory(stacks/bluetooth/nimble)
if(NOT TPP_LINK_BOARD STREQUAL "host")
  return()
endif()

add_library(tpp_link_nimble_layout STATIC layout.c)
target_include_directories(tpp_link_nimble_layout PUBLIC "${TPP_REPO_ROOT}")
target_link_libraries(tpp_link_nimble_layout PUBLIC tpp_link_headers tpp_link_bluetooth_layout PRIVATE tpp_link_warnings)

if(TPP_BUILD_TESTS)
  tpp_link_host_test(nimble_layout_test layout_test.cc tpp_link_nimble_layout)
endif()
