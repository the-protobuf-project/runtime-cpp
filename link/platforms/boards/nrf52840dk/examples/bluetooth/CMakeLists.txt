# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Build test of Link over Bluetooth LE on the nRF52840 DK: west build -b nrf52840dk/nrf52840 <this folder>. It compiles and links; it has never run on a board.
cmake_minimum_required(VERSION 3.20.0)
set(EXTRA_CONF_FILE "${CMAKE_CURRENT_LIST_DIR}/../../bluetooth.conf") # the Link options of the board
list(APPEND ZEPHYR_EXTRA_MODULES "${CMAKE_CURRENT_LIST_DIR}/../../../../zephyr") # the Zephyr module of Link: link/platforms/zephyr
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(link_bluetooth)
target_sources(app PRIVATE src/main.cpp)
