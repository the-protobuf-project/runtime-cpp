# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.16)
# The starter device in C++ on an ESP32-S3: the device of ../device.hpp (the source that the computer build runs too) over the Link component of the board, which these lines add
# before project(). It compiles and links; it has never run on a device (no board was flashed). The generated headers are copies of the golden files of the plugin
# (../golden/starter_device/*.golden): this file copies them under their real names into the build directory. The messages are nanopb's (../../golden/starter_nanopb, copied the same
# way), and nanopb itself is not in this repository: TPP_NANOPB_DIR names its folder (the C project's nanopb.cmake).
# Defaults: Bluetooth (NimBLE, the peripheral advertises STARTER_NAME). The alternative is chosen by Kconfig ("Starter device (C++)" in menuconfig):
#   UDP over Wi-Fi: idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.udp" set-target esp32s3 build   (set the SSID, the password and the peer in menuconfig)
get_filename_component(tpp_root "${CMAKE_CURRENT_LIST_DIR}/../../../../.." ABSOLUTE) # the repository: runtime-cpp
get_filename_component(cpp_dir "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
list(APPEND EXTRA_COMPONENT_DIRS "${tpp_root}/link/platforms/boards/esp32s3/tpp_link")
foreach(file acme/thermo/v1/thermo.link.hpp acme/thermo/v1/thermo.service.hpp link.table.hpp)
    configure_file("${cpp_dir}/golden/starter_device/${file}.golden" "${CMAKE_BINARY_DIR}/starter_gen/${file}" COPYONLY) # re-runs CMake when a copy changes
endforeach()
include("${tpp_root}/link/examples/starter/esp32s3/nanopb.cmake")
starter_nanopb_copies("${tpp_root}/link/examples/starter")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(starter_device_cpp)
