# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.13)
# A Link UDP link over the radio of the Pico 2 W (optional target tpp_link_udp), in a FreeRTOS task. Licence: the Pico SDK's licence for the radio (cyw43-driver) allows it on Pico W family boards only. COMPILES AND LINKS for the Pico 2 W and has never run on a board. Configure (the SDK, the kernel and the toolchain are the caller's):
#   cmake -G Ninja -S . -B build -DPICO_BOARD=pico2_w -DPICO_SDK_PATH=<pico-sdk> -DFREERTOS_KERNEL_PATH=<FreeRTOS-Kernel> [-DPICO_TOOLCHAIN_PATH=<bin of arm-none-eabi-gcc>]
set(FREERTOS_CONFIG_FILE_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../config") # FreeRTOSConfig.h, lwipopts.h
set(TPP_LINK_CONFIG_DIR "${FREERTOS_CONFIG_FILE_DIRECTORY}")
include("${PICO_SDK_PATH}/external/pico_sdk_import.cmake")
include("${FREERTOS_KERNEL_PATH}/portable/ThirdParty/Community-Supported-Ports/GCC/RP2350_ARM_NTZ/FreeRTOS_Kernel_import.cmake") # before project()
project(link_pico2w_udp C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
pico_sdk_init()
# The two lines of the board: the library, and the kernel with its heap.
include("${CMAKE_CURRENT_LIST_DIR}/../../tpp_link.cmake")
# The network and the peer are the caller's: -DTPP_EXAMPLE_WIFI_SSID=... -DTPP_EXAMPLE_WIFI_PASSWORD=... (nothing secret is in this repository) and -DTPP_EXAMPLE_PEER="a.b.c.d:port".
set(TPP_EXAMPLE_WIFI_SSID "ssid" CACHE STRING "The SSID of the network")
set(TPP_EXAMPLE_WIFI_PASSWORD "password" CACHE STRING "Its password")
set(TPP_EXAMPLE_PEER "192.0.2.9:4001" CACHE STRING "The peer, a.b.c.d:port")
add_executable(link_pico2w_udp main.c)
target_link_libraries(link_pico2w_udp tpp_link_udp tpp_link FreeRTOS-Kernel-Heap4 pico_stdlib)
target_include_directories(link_pico2w_udp PRIVATE "${TPP_LINK_CONFIG_DIR}")
target_compile_definitions(link_pico2w_udp PRIVATE TPP_EXAMPLE_WIFI_SSID="${TPP_EXAMPLE_WIFI_SSID}" TPP_EXAMPLE_WIFI_PASSWORD="${TPP_EXAMPLE_WIFI_PASSWORD}" TPP_EXAMPLE_PEER="${TPP_EXAMPLE_PEER}")
target_link_options(link_pico2w_udp PRIVATE "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/link_pico2w_udp.map") # for the sizes: how much of the image is Link's
set_source_files_properties(main.c PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror")
