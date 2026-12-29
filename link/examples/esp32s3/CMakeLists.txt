# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.16)
# The thermometer device on an ESP32-S3: the application of link/examples/thermometer/device.hpp (the source that the host program runs too) over the
# Link component of the board, which these lines add before project(). It compiles and links; Bluetooth, USB serial and UDP over Wi-Fi have run on a board; MQTT has not been recorded to complete a call (README.md of this folder).
# Defaults: Bluetooth (NimBLE, the peripheral advertises LINK_EXAMPLE_NAME). The alternatives are chosen by Kconfig ("Thermometer example" in menuconfig):
#   UDP over Wi-Fi: idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.udp" set-target esp32s3 build   (set the SSID, the password and the peer in menuconfig)
#   MQTT over Wi-Fi: the same with "sdkconfig.defaults;sdkconfig.mqtt" (C++ only)
#   serial over the chip's USB socket: the same with "sdkconfig.defaults;sdkconfig.usb"
#   the C twin of main.cpp (main_c.c): add sdkconfig.c to that list; it takes the same transport choice.
get_filename_component(tpp_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE) # the repository: runtime-cpp
list(APPEND EXTRA_COMPONENT_DIRS "${tpp_root}/link/platforms/boards/esp32s3/tpp_link")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(thermometer)
