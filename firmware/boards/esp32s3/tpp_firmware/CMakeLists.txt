# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The device library for the ESP32-S3 as one ESP-IDF component: the firmware library of the modules of firmware/modules.cmake (the runner, the life states, the parts, the alarms, the wiring
# table, the crash loop rule) and the ESP-IDF implementation of tpp/hw.h of firmware/hw/esp-idf (pins, restart, reset reason, watchdog, retained block). The component is
# this directory; its name is the name of the directory, "tpp_firmware". It sits on Link's component, tpp_link (link/platforms/boards/esp32s3/tpp_link), and so a project
# adds both with two lines in its top-level CMakeLists.txt, before project():
#   list(APPEND EXTRA_COMPONENT_DIRS "<repository>/link/platforms/boards/esp32s3/tpp_link" "<repository>/firmware/boards/esp32s3/tpp_firmware")
# and lists tpp_firmware in the REQUIRES of the component that includes "tpp/firmware.hpp". Options: idf.py menuconfig, "Firmware". Written like tpp_link: only code that
# uses no CONFIG_ symbol is above idf_component_register, because ESP-IDF reads this file once without the configuration, to learn the requirements.
get_filename_component(tpp_fw_dir "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE) # firmware/
get_filename_component(tpp_fw_root "${tpp_fw_dir}/.." ABSOLUTE)                   # the repository: runtime-cpp (the root of "link/..." includes)

# CONFIGURE_DEPENDS (a new file re-runs CMake) is not allowed in the script mode of the first read.
set(tpp_glob_flags)
if(NOT CMAKE_SCRIPT_MODE_FILE)
    set(tpp_glob_flags CONFIGURE_DEPENDS)
endif()
include("${tpp_fw_dir}/modules.cmake")                                  # TPP_FW_MODULES: one folder per module, from the bottom
set(tpp_fw_cpp)
set(tpp_fw_include "${tpp_fw_dir}/include" "${tpp_fw_dir}/crypto/include")
foreach(tpp_module IN LISTS TPP_FW_MODULES)
    file(GLOB tpp_module_cpp ${tpp_glob_flags} "${tpp_fw_dir}/${tpp_module}/src/*.cpp") # the library: C++20, no framework header
    list(APPEND tpp_fw_cpp ${tpp_module_cpp})
    list(APPEND tpp_fw_include "${tpp_fw_dir}/${tpp_module}/include")
endforeach()
file(GLOB tpp_fw_hw ${tpp_glob_flags} "${tpp_fw_dir}/hw/esp-idf/*.c")  # tpp/hw.h for ESP-IDF: C11, reaches ESP-IDF headers

# The public include directories are the library's (tpp/firmware.hpp, tpp/hw.h, and one per module). Link's headers and its "link/..." root come with tpp_link, which is public because the
# library's headers include them. Everything ESP-IDF is private: no header of this component names a framework.
idf_component_register(
    SRCS ${tpp_fw_cpp} ${tpp_fw_hw}
    INCLUDE_DIRS ${tpp_fw_include}
    PRIV_INCLUDE_DIRS "${tpp_fw_dir}/hw/esp-idf"
    REQUIRES tpp_link
    PRIV_REQUIRES esp_driver_gpio esp_driver_ledc esp_adc esp_driver_rmt esp_rom esp_system esp_hw_support esp_hal_wdt hal soc freertos esp_common nvs_flash)

# The warnings of the repository, as errors, on our sources only (never ESP-IDF's or the application's). The library reaches no ESP-IDF header, so it is held to
# -Wpedantic as well, and to no exceptions and no RTTI (the C++ layer of Link is written for that). The hw files reach ESP-IDF headers, which are not clean under
# -Wpedantic: it is left off for them, as tpp_link does for its own files that reach ESP-IDF. ESP-IDF's own flags turn five kinds of warning into plain warnings
# (-Wno-error=unused-function, ...=unused-variable, ...=unused-but-set-variable, ...=deprecated-declarations, ...=extra); the -Werror= after them puts them back.
set_source_files_properties(${tpp_fw_cpp} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wpedantic;-Wconversion;-Wshadow;-Werror;-Werror=unused-function;-Werror=unused-variable;-Werror=unused-but-set-variable;-Werror=deprecated-declarations;-Werror=extra;-fno-exceptions;-fno-rtti")
set_source_files_properties(${tpp_fw_hw} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror;-Werror=unused-function;-Werror=unused-variable;-Werror=unused-but-set-variable;-Werror=deprecated-declarations;-Werror=extra")

# Link's own protection (firmware.yaml: encryption:): the crypto interface over ESP-IDF's Mbed TLS, and the C file with the key, which the build made (crypto/encryption.cmake).
# Mbed TLS is asked for only here, so a build without encryption links nothing of it.
if(CONFIG_TPP_FW_ENCRYPTION)
    set(tpp_fw_crypto "${tpp_fw_dir}/crypto/src/psa.c" "${tpp_fw_dir}/crypto/src/random_esp32s3.c")
    set_source_files_properties(${tpp_fw_crypto} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror")
    idf_build_get_property(tpp_fw_key TPP_FW_LINK_KEY_C)
    target_sources(${COMPONENT_LIB} PRIVATE ${tpp_fw_crypto} ${tpp_fw_key})
    idf_component_optional_requires(PRIVATE mbedtls)
endif()

# The library is C++20 (std::span, the atomics of <atomic>); ESP-IDF 6.1 compiles C++ as gnu++26 by its own option, which stays (as for tpp_link).
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_20)
