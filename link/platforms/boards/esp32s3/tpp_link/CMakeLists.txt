# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The Link runtime for the ESP32-S3 as one ESP-IDF component (api.md section 7.1, board A): the C core, the conn layer, the hand-over queue, the UDP, serial and
# Bluetooth drivers with their C++ headers, the FreeRTOS OS port in its ESP-IDF flavour, lwIP's sockets header, the esp-idf UART port, the NimBLE port when
# stacks/bluetooth/nimble has sources (else the stub, which answers UNSUPPORTED), and the board esp32s3. The component is this directory; its name is the
# name of the directory, "tpp_link". A project adds it with one line in its top-level CMakeLists.txt, before project():
#   list(APPEND EXTRA_COMPONENT_DIRS "<repository>/link/platforms/boards/esp32s3/tpp_link")
# and lists tpp_link in the REQUIRES of the component that calls the factories. Options: idf.py menuconfig, "Link". The C++ layer needs C++20: see the end.
# Only the code that uses no CONFIG_ symbol is above idf_component_register: ESP-IDF reads this file once without the configuration, to learn the requirements.
get_filename_component(tpp_link_root "${CMAKE_CURRENT_LIST_DIR}/../../../../.." ABSOLUTE) # the repository: runtime-cpp
set(tpp_link_dir "${tpp_link_root}/link")
set(tpp_platforms "${tpp_link_dir}/platforms")
include("${tpp_platforms}/os/freertos/idf.cmake") # TPP_OS_FREERTOS_SRCS (os.c) and tpp_os_freertos_apply

# CONFIGURE_DEPENDS (a new file re-runs CMake) is not allowed in the script mode of the first read.
set(tpp_glob_flags)
if(NOT CMAKE_SCRIPT_MODE_FILE)
    set(tpp_glob_flags CONFIGURE_DEPENDS)
endif()
file(GLOB_RECURSE tpp_core_srcs ${tpp_glob_flags} "${tpp_link_dir}/src/tpp/*.c")
# The portable part of the drivers: no ESP-IDF header is included by these files, so they are held to -Wpedantic as well.
set(tpp_portable_srcs ${tpp_core_srcs} "${tpp_link_dir}/hub/hub.c"
    "${tpp_link_dir}/drivers/conn/conn.c" "${tpp_link_dir}/drivers/conn/hooks.c" "${tpp_link_dir}/drivers/conn/step.c" "${tpp_link_dir}/drivers/shared/pump.c"
    "${tpp_link_dir}/drivers/shared/handover.c" "${tpp_link_dir}/drivers/serial/pty.c" "${tpp_link_dir}/drivers/serial/pty_io.c"
    "${tpp_link_dir}/drivers/serial/connect.c" "${tpp_link_dir}/drivers/bluetooth/connect.c" "${tpp_link_dir}/drivers/bluetooth/hooks.c"
    "${tpp_link_dir}/drivers/bluetooth/machine.c" "${tpp_link_dir}/drivers/bluetooth/post.c" "${tpp_link_dir}/drivers/bluetooth/layout.c")
foreach(name connect link net net_links route rules setup subscribe) # MQTT: the driver; its small client is below
    list(APPEND tpp_portable_srcs "${tpp_link_dir}/drivers/mqtt/src/${name}.c")
endforeach()
# What reaches an ESP-IDF header (lwIP, FreeRTOS, the UART driver, esp_random): -Wpedantic is left off, as the headers of ESP-IDF are not clean under it.
set(tpp_idf_srcs ${TPP_OS_FREERTOS_SRCS} "${tpp_link_dir}/drivers/udp/udp.c" "${tpp_link_dir}/drivers/udp/wait.c" "${tpp_link_dir}/drivers/udp/connect.c"
    "${tpp_platforms}/stacks/uart/esp-idf/esp_idf.c" "${tpp_platforms}/stacks/uart/esp-idf/io.c" "${tpp_platforms}/stacks/uart/esp-idf/usb.c" "${tpp_platforms}/boards/esp32s3/board.c")
foreach(name client decode encode io peer peer_enc props receive wire)
    list(APPEND tpp_idf_srcs "${tpp_platforms}/stacks/mqtt/client/${name}.c")
endforeach()
# The stack ports of the Bluetooth binding: every .c of stacks/bluetooth/nimble when NimBLE is on (found when they exist), else the stub.
file(GLOB tpp_nimble_srcs ${tpp_glob_flags} "${tpp_platforms}/stacks/bluetooth/nimble/*.c")

idf_component_register(
    SRCS ${tpp_portable_srcs} ${tpp_idf_srcs}
    INCLUDE_DIRS "${tpp_link_root}" "${tpp_link_dir}/include" "${tpp_platforms}/boards/esp32s3" # the C and C++ headers, and board.h
    PRIV_INCLUDE_DIRS "${tpp_link_dir}/src" # the core's private headers
    PRIV_REQUIRES freertos esp_timer esp_hw_support esp_common esp_driver_uart esp_driver_usb_serial_jtag lwip bootloader_support)

# The optional requirements (they exist only if the component is in the build): the Bluetooth controller of the nonce check and of NimBLE, and Wi-Fi.
if(COMMAND idf_component_optional_requires)
    idf_component_optional_requires(PRIVATE bt esp_wifi)
else()
    target_link_libraries(${COMPONENT_LIB} PRIVATE idf::bt idf::esp_wifi)
endif()

if(CONFIG_BT_NIMBLE_ENABLED AND tpp_nimble_srcs)
    target_sources(${COMPONENT_LIB} PRIVATE ${tpp_nimble_srcs})
    # The same warnings as errors. NimBLE's own header os/os_mbuf.h (ESP-IDF 6.1.0, _os_mbuf_trailingspace) trips -Wconversion in every file that includes it,
    # so a port file wraps its NimBLE includes in #pragma GCC diagnostic ignored "-Wconversion".
    set_source_files_properties(${tpp_nimble_srcs} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror")
else()
    target_sources(${COMPONENT_LIB} PRIVATE "${tpp_link_dir}/drivers/bluetooth/stub.c")
    list(APPEND tpp_portable_srcs "${tpp_link_dir}/drivers/bluetooth/stub.c")
endif()

# The warnings of the repository on our sources only (as errors): the component's own files, never ESP-IDF's or the application's.
set_source_files_properties(${tpp_portable_srcs} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Wconversion;-Wshadow;-Werror")
tpp_os_freertos_apply(${COMPONENT_LIB}) # defines TPP_OS_FREERTOS_IDF (the flavour of os.c) and holds os.c to the warnings
set_source_files_properties(${tpp_idf_srcs} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror")
target_compile_definitions(${COMPONENT_LIB} PRIVATE "TPP_SOCKETS_H=\"link/platforms/stacks/sockets/lwip.h\"") # the UDP driver's sockets port: lwIP's

# The core's options change the layout of the state that the C++ layer sizes at compile time, so every user sees the same values (they are public).
foreach(opt COUNTERS CALLS STREAM STREAMING)
    if(CONFIG_TPP_LINK_${opt})
        target_compile_definitions(${COMPONENT_LIB} PUBLIC TPP_LINK_${opt}=1)
    else()
        target_compile_definitions(${COMPONENT_LIB} PUBLIC TPP_LINK_${opt}=0)
    endif()
endforeach()

# The C++ layer (tpp/link.hpp, the udp::, serial:: and bluetooth:: factories) is C++20 and builds with no exceptions and no RTTI, which ESP-IDF's defaults give
# (CONFIG_COMPILER_CXX_EXCEPTIONS and CONFIG_COMPILER_CXX_RTTI off). The component asks for the language level by a CMake feature, which adds -std=gnu++20 only
# where the compiler's own default is lower; ESP-IDF 6.1 compiles C++ as gnu++26 by its own option, which stays. The component has no C++ source of its own.
target_compile_features(${COMPONENT_LIB} INTERFACE cxx_std_20)
