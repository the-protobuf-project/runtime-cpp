# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The Link runtime for the Raspberry Pi Pico 2 W (RP2350) as libraries of a Pico SDK project (api.md section 7.1, board B): the C core, the conn layer, the hand-over
# queue, the serial driver and the Bluetooth binding with their C++ headers, the FreeRTOS OS port (upstream FreeRTOS-Kernel, RP2350_ARM_NTZ port), the UART port over
# the Pico SDK and the board pico2w. Optional targets, off the default: tpp_link_udp (UDP over lwIP and the radio) and tpp_link_btstack (the Bluetooth port over BTstack
# and the radio). Licence: the Pico SDK's licence for the radio (cyw43-driver) allows it on Pico W family boards only and BTstack's own licence forbids commercial use
# without an agreement with its authors, so those two targets are optional and nothing else of Link depends on them; no line of either is copied into this repository.
#
# A project adds it with two lines, after pico_sdk_init() and after FreeRTOS_Kernel_import.cmake (which comes before project()):
#   include("<repository>/link/platforms/boards/pico2w/tpp_link.cmake")
#   target_link_libraries(app tpp_link FreeRTOS-Kernel-Heap4)     # (plus tpp_link_udp, or tpp_link_btstack, or tpp_link_bluetooth_stub)
# The project owns FreeRTOSConfig.h (see examples/config for one that fits), and lwipopts.h and btstack_config.h for the optional targets: set TPP_LINK_CONFIG_DIR to
# the directory that holds them before the include (default: FREERTOS_CONFIG_FILE_DIRECTORY). The configuration needs a 32-bit tick count, task notifications,
# INCLUDE_xTaskGetCurrentTaskHandle, and (for the optional targets) dynamic allocation, recursive mutexes, counting semaphores and timers.
# Options (cache variables, set before the include): TPP_LINK_COUNTERS, TPP_LINK_CALLS, TPP_LINK_STREAM, TPP_LINK_STREAMING (as in link/CMakeLists.txt; public: every user sees the same
# values), TPP_LINK_BT_MAX_UNIT (the largest unit of the Bluetooth port, 20..514; HCI_ACL_PAYLOAD_SIZE of btstack_config.h must hold it + 7).
# COMPILES ONLY: nothing of it has run on a board.
if(TARGET tpp_link)
  return()
endif()
if(NOT TARGET pico_stdlib OR NOT TARGET FreeRTOS-Kernel)
  message(FATAL_ERROR "tpp_link.cmake: include it after pico_sdk_init() and after FreeRTOS_Kernel_import.cmake (which comes before project())")
endif()
get_filename_component(tpp_root "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE) # the repository: runtime-cpp
set(tpp_link_dir "${tpp_root}/link")
set(tpp_platforms "${tpp_link_dir}/platforms")
set(tpp_board_dir "${tpp_platforms}/boards/pico2w")
if(NOT TPP_LINK_CONFIG_DIR AND FREERTOS_CONFIG_FILE_DIRECTORY)
  set(TPP_LINK_CONFIG_DIR "${FREERTOS_CONFIG_FILE_DIRECTORY}")
endif()
option(TPP_LINK_COUNTERS "Keep the event counters in the link state (spec.md section 13)" ON)
option(TPP_LINK_CALLS "Keep calls (REQUEST, REPLY, CANCEL)" ON)
option(TPP_LINK_STREAM "Keep the stream binding (COBS frame), which a serial line needs" ON)
option(TPP_LINK_STREAMING "Keep streaming calls (ITEM, END, RITEM, GRANT, RGRANT; needs calls)" ON)
if(NOT TPP_LINK_CALLS)
  set(TPP_LINK_STREAMING OFF) # streaming needs calls
endif()
set(TPP_LINK_BT_MAX_UNIT 244 CACHE STRING "The largest unit of the Bluetooth port, 20..514 (the ATT MTU offered is this + 3)")

file(GLOB_RECURSE tpp_core_srcs CONFIGURE_DEPENDS "${tpp_link_dir}/src/tpp/*.c")
# The portable part: no Pico SDK or FreeRTOS header is included by these files, so they are held to -std=c11 and -Wpedantic as well.
set(tpp_portable_srcs ${tpp_core_srcs} "${tpp_link_dir}/hub/hub.c"
    "${tpp_link_dir}/drivers/conn/conn.c" "${tpp_link_dir}/drivers/conn/hooks.c" "${tpp_link_dir}/drivers/conn/step.c" "${tpp_link_dir}/drivers/shared/pump.c"
    "${tpp_link_dir}/drivers/shared/handover.c" "${tpp_link_dir}/drivers/serial/pty.c" "${tpp_link_dir}/drivers/serial/pty_io.c"
    "${tpp_link_dir}/drivers/serial/connect.c" "${tpp_link_dir}/drivers/bluetooth/connect.c" "${tpp_link_dir}/drivers/bluetooth/hooks.c"
    "${tpp_link_dir}/drivers/bluetooth/machine.c" "${tpp_link_dir}/drivers/bluetooth/post.c" "${tpp_link_dir}/drivers/bluetooth/layout.c")
# What reaches a Pico SDK or FreeRTOS header: -Wpedantic is left off.
set(tpp_pico_srcs "${tpp_platforms}/os/freertos/os.c" "${tpp_board_dir}/board.c" "${tpp_platforms}/stacks/uart/pico/pico_uart.c"
    "${tpp_platforms}/stacks/uart/pico/dev.c" "${tpp_platforms}/stacks/uart/pico/io.c")
set(tpp_warn_opts -Wall -Wextra -Wconversion -Wshadow -Werror)

add_library(tpp_link STATIC ${tpp_portable_srcs} ${tpp_pico_srcs})
target_include_directories(tpp_link PUBLIC "${tpp_root}" "${tpp_link_dir}/include" "${tpp_board_dir}" PRIVATE "${tpp_link_dir}/src")
target_link_libraries(tpp_link PUBLIC pico_stdlib FreeRTOS-Kernel PRIVATE pico_rand hardware_uart hardware_gpio hardware_irq hardware_timer)
# The clock is time_us_64 of the hardware timer, not the kernel's tick count (os/freertos/flavour.h, api.md section 7.1).
set_source_files_properties("${tpp_platforms}/os/freertos/os.c" PROPERTIES COMPILE_DEFINITIONS TPP_OS_FREERTOS_PICO)
set_source_files_properties(${tpp_portable_srcs} PROPERTIES COMPILE_OPTIONS "-std=c11;-Wpedantic;${tpp_warn_opts}")
set_source_files_properties(${tpp_pico_srcs} PROPERTIES COMPILE_OPTIONS "${tpp_warn_opts}")
foreach(opt COUNTERS CALLS STREAM STREAMING)
  target_compile_definitions(tpp_link PUBLIC TPP_LINK_${opt}=$<BOOL:${TPP_LINK_${opt}}>)
endforeach()
target_compile_definitions(tpp_link PUBLIC TPP_BT_PORT_MAX_UNIT=${TPP_LINK_BT_MAX_UNIT}u)
target_compile_features(tpp_link INTERFACE cxx_std_20) # the C++ layer (tpp/link.hpp): no exceptions and no RTTI, which the Pico SDK's defaults give

# The Bluetooth binding without a stack: every function of the port answers UNSUPPORTED, so the same application builds. Not in tpp_link: with a port the two would clash.
add_library(tpp_link_bluetooth_stub STATIC "${tpp_link_dir}/drivers/bluetooth/stub.c")
target_link_libraries(tpp_link_bluetooth_stub PUBLIC tpp_link)
set_source_files_properties("${tpp_link_dir}/drivers/bluetooth/stub.c" PROPERTIES COMPILE_OPTIONS "-std=c11;-Wpedantic;${tpp_warn_opts}")

# Optional: UDP over the radio. The sockets are lwIP's (stacks/sockets/lwip.h) on the SDK's lwIP with FreeRTOS; the radio is started by the application (cyw43_arch_init).
if(TARGET pico_cyw43_arch_lwip_sys_freertos)
add_library(tpp_link_udp STATIC "${tpp_link_dir}/drivers/udp/udp.c" "${tpp_link_dir}/drivers/udp/wait.c" "${tpp_link_dir}/drivers/udp/connect.c")
target_link_libraries(tpp_link_udp PUBLIC tpp_link pico_cyw43_arch_lwip_sys_freertos)
target_compile_definitions(tpp_link_udp PRIVATE "TPP_SOCKETS_H=\"link/platforms/stacks/sockets/lwip.h\"")
set_source_files_properties("${tpp_link_dir}/drivers/udp/udp.c" "${tpp_link_dir}/drivers/udp/wait.c" "${tpp_link_dir}/drivers/udp/connect.c" PROPERTIES COMPILE_OPTIONS "${tpp_warn_opts}")
if(TPP_LINK_CONFIG_DIR)
  target_include_directories(tpp_link_udp PRIVATE "${TPP_LINK_CONFIG_DIR}") # lwipopts.h
endif()
endif()

# Optional: the Bluetooth port over BTstack and the CYW43439. The two attribute tables are compiled from the .gatt files by the SDK's tool into the build folder.
set(tpp_btstack_dir "${tpp_platforms}/stacks/bluetooth/btstack")
set(tpp_btstack_srcs "${tpp_btstack_dir}/port.c" "${tpp_btstack_dir}/events.c" "${tpp_btstack_dir}/start.c" "${tpp_btstack_dir}/db_plain.c"
    "${tpp_btstack_dir}/db_encrypted.c" "${tpp_btstack_dir}/layout.c")
if(COMMAND pico_btstack_make_gatt_header AND TARGET pico_btstack_ble AND TARGET pico_btstack_cyw43)
add_library(tpp_link_btstack_port STATIC ${tpp_btstack_srcs})
target_link_libraries(tpp_link_btstack_port PUBLIC tpp_link pico_btstack_ble pico_btstack_cyw43 pico_cyw43_arch_sys_freertos)
# GNU ld on a bare-metal target has no predefined RESCAN group: the two libraries are put between --start-group and --end-group.
foreach(lang C CXX)
  set(CMAKE_${lang}_LINK_GROUP_USING_RESCAN "LINKER:--start-group" "LINKER:--end-group")
  set(CMAKE_${lang}_LINK_GROUP_USING_RESCAN_SUPPORTED TRUE)
endforeach()
# The binding (in tpp_link) calls the port and the port calls tpp_bt_post (in tpp_link): two static libraries that need each other, so the linker rescans them.
# tpp_link_btstack is what a project links: the port, and the group.
add_library(tpp_link_btstack INTERFACE)
target_link_libraries(tpp_link_btstack INTERFACE tpp_link_btstack_port "$<LINK_GROUP:RESCAN,tpp_link,tpp_link_btstack_port>")
pico_btstack_make_gatt_header(tpp_link_btstack_port PRIVATE "${tpp_btstack_dir}/link_service.gatt")
pico_btstack_make_gatt_header(tpp_link_btstack_port PRIVATE "${tpp_btstack_dir}/link_service_encrypted.gatt")
# The radio's driver without lwIP (the image has no Wi-Fi network stack), unless the image also has UDP: -DTPP_LINK_BT_WITH_LWIP=ON then (it needs lwipopts.h too).
option(TPP_LINK_BT_WITH_LWIP "The image has lwIP (tpp_link_udp) next to the BTstack port: the radio's driver is built with it" OFF)
target_compile_definitions(tpp_link_btstack_port PUBLIC CYW43_LWIP=$<BOOL:${TPP_LINK_BT_WITH_LWIP}>)
set_source_files_properties(${tpp_btstack_srcs} PROPERTIES COMPILE_OPTIONS "${tpp_warn_opts}")
if(TPP_LINK_CONFIG_DIR)
  target_include_directories(tpp_link_btstack_port PRIVATE "${TPP_LINK_CONFIG_DIR}") # btstack_config.h
endif()
endif()
