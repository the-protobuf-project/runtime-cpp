# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.13)
# The thermometer device of link/examples/thermometer over Bluetooth LE on the Pico 2 W (optional target tpp_link_btstack), in a FreeRTOS task. Licence: BTstack's own licence forbids commercial use without an agreement with its authors, and the Pico SDK's licence for the radio allows it on Pico W family boards only. COMPILES AND LINKS for the Pico 2 W and has never run on a board. Configure (the SDK, the kernel and the toolchain are the caller's):
#   cmake -G Ninja -S . -B build -DPICO_BOARD=pico2_w -DPICO_SDK_PATH=<pico-sdk> -DFREERTOS_KERNEL_PATH=<FreeRTOS-Kernel> [-DPICO_TOOLCHAIN_PATH=<bin of arm-none-eabi-gcc>]
set(FREERTOS_CONFIG_FILE_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/../config") # FreeRTOSConfig.h, btstack_config.h
set(TPP_LINK_CONFIG_DIR "${FREERTOS_CONFIG_FILE_DIRECTORY}")
include("${PICO_SDK_PATH}/external/pico_sdk_import.cmake")
include("${FREERTOS_KERNEL_PATH}/portable/ThirdParty/Community-Supported-Ports/GCC/RP2350_ARM_NTZ/FreeRTOS_Kernel_import.cmake") # before project()
project(link_pico2w_bluetooth C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
pico_sdk_init()
# The two lines of the board: the library, and the kernel with its heap.
include("${CMAKE_CURRENT_LIST_DIR}/../../tpp_link.cmake")
add_executable(link_pico2w_bluetooth main.cpp)
target_link_libraries(link_pico2w_bluetooth tpp_link_btstack tpp_link FreeRTOS-Kernel-Heap4 pico_stdlib)
target_include_directories(link_pico2w_bluetooth PRIVATE "${TPP_LINK_CONFIG_DIR}")
target_link_options(link_pico2w_bluetooth PRIVATE "-Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/link_pico2w_bluetooth.map") # for the sizes: how much of the image is Link's
set_source_files_properties(main.cpp PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror;-Wno-volatile") # -Wno-volatile: portmacro.h of the FreeRTOS port increments a volatile array, deprecated in C++20
