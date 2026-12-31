# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20)

# The language standards live in link/bazel/language.bzl, the one place to change them (as in link/CMakeLists.txt).
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../link/bazel/language.bzl" tpp_language)
string(REGEX MATCH "C_STD = \"c([0-9]+)\"" _ "${tpp_language}")
set(TPP_C_STANDARD "${CMAKE_MATCH_1}")
string(REGEX MATCH "CXX_STD = \"c\\+\\+([0-9]+)\"" _ "${tpp_language}")
set(TPP_CXX_STANDARD "${CMAKE_MATCH_1}")
if(NOT TPP_C_STANDARD OR NOT TPP_CXX_STANDARD)
  message(FATAL_ERROR "cannot read C_STD and CXX_STD from link/bazel/language.bzl")
endif()

# The firmware member: a CMake project of its own (cmake -S firmware) that the root CMakeLists.txt also adds, after link. Its public target is tpp::firmware
# (the runner, the life states, the parts, the wiring table and the application base support, C++20). It needs the link member and the hw functions of tpp/hw.h,
# which an implementation gives: tpp::firmware_hw_sim on a computer; hw/esp-idf is another worker's. link never includes this member.
project(tpp_firmware VERSION 0.0.0 LANGUAGES C CXX)
get_filename_component(TPP_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(CMAKE_C_STANDARD "${TPP_C_STANDARD}")
set(CMAKE_CXX_STANDARD "${TPP_CXX_STANDARD}")
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TPP_BUILD_TESTS "Build and register the tests" ON)
# The tests use googletest when it is installed or when link built one (TPP_GOOGLETEST_DIR of link); else the stand-in of link/tests/minigtest.
# -Werror only when this is the top-level project, so a newer compiler in a user's project cannot break their build.
if(PROJECT_IS_TOP_LEVEL)
  set(tpp_werror_default ON)
else()
  set(tpp_werror_default OFF)
endif()
option(TPP_WERROR "Treat warnings as errors" ${tpp_werror_default})

# Built alone, the member brings link in (its own tests stay off: they are link's). Sanitizers, as for link: -DCMAKE_CXX_FLAGS=-fsanitize=address,undefined (Bazel: --config=asan).
if(NOT TARGET tpp_link)
  set(tpp_fw_tests ${TPP_BUILD_TESTS})
  set(TPP_BUILD_TESTS OFF)
  add_subdirectory("${TPP_REPO_ROOT}/link" link)
  set(TPP_BUILD_TESTS ${tpp_fw_tests})
endif()

add_library(tpp_firmware_warnings INTERFACE)
target_compile_options(tpp_firmware_warnings INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
if(TPP_WERROR)
  target_compile_options(tpp_firmware_warnings INTERFACE -Werror)
endif()

# The library: C++20 without exceptions or RTTI, no heap. It calls tpp_hw_* and tpp_os_*, which the hw implementation and the OS port of the build define.
# One folder per module (modules.cmake, docs/layout.md). tpp_firmware_headers carries the include roots of every module, the umbrella and hw interface (include/) and
# the repository (link/drivers/...); each module with sources is an object library (tpp_firmware_<module>, its folder's CMakeLists.txt), and tpp_firmware is the one
# archive of all their objects, so a linker that reads an archive once (GNU ld) needs no order between the modules.
include(modules.cmake)
add_library(tpp_firmware_headers INTERFACE)
target_include_directories(tpp_firmware_headers INTERFACE include crypto/include "${TPP_REPO_ROOT}")
foreach(tpp_module IN LISTS TPP_FW_MODULES)
  target_include_directories(tpp_firmware_headers INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/${tpp_module}/include")
endforeach()
target_compile_features(tpp_firmware_headers INTERFACE cxx_std_20)
target_link_libraries(tpp_firmware_headers INTERFACE tpp_link_cpp tpp_link_conn tpp_link_handover tpp_link)
if(TARGET tpp_link_os)
  target_link_libraries(tpp_firmware_headers INTERFACE tpp_link_os) # the OS port of the board of the build (host: posix)
endif()

# tpp_firmware_module(NAME SOURCES...): the object library of one module, whose objects go into tpp_firmware.
function(tpp_firmware_module name)
  add_library(tpp_firmware_${name} OBJECT ${ARGN})
  target_compile_options(tpp_firmware_${name} PRIVATE -fno-exceptions -fno-rtti)
  target_link_libraries(tpp_firmware_${name} PRIVATE tpp_firmware_headers tpp_firmware_warnings)
  target_sources(tpp_firmware PRIVATE $<TARGET_OBJECTS:tpp_firmware_${name}>)
endfunction()

add_library(tpp_firmware STATIC)
target_link_libraries(tpp_firmware PUBLIC tpp_firmware_headers)
foreach(tpp_module IN LISTS TPP_FW_MODULES)
  if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${tpp_module}/CMakeLists.txt") # common is headers only
    add_subdirectory(${tpp_module})
  endif()
endforeach()
add_library(tpp::firmware ALIAS tpp_firmware)
if(TPP_LINK_SECURITY) # Link's own protection: the crypto interface over Mbed TLS (crypto/), and the key of the project when it has one
  add_subdirectory(crypto)
  if(TARGET tpp_firmware_crypto)
    target_link_libraries(tpp_firmware PUBLIC tpp_firmware_crypto)
  endif()
endif()

# The standard device service (device/): sources that a project compiles itself, because they need the project's generated messages (gen/nanopb) and Link table (gen/link).
add_library(tpp_firmware_device INTERFACE)
foreach(tpp_file device_commands device_events device_pins device_service device_settings)
  target_sources(tpp_firmware_device INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/device/src/${tpp_file}.cpp")
endforeach()
target_include_directories(tpp_firmware_device INTERFACE device/include)
target_link_libraries(tpp_firmware_device INTERFACE tpp_firmware)
add_library(tpp::firmware_device ALIAS tpp_firmware_device)

# The command-line client of a service (ctl/): what the generated gen/host/NAME.ctl.cpp of a project calls. For a computer only: it uses the heap and Link's serial driver.
if(TARGET tpp_link_serial AND TARGET tpp_link_nanopb)
  add_library(tpp_firmware_ctl STATIC ctl/src/feed.cpp ctl/src/help.cpp ctl/src/json.cpp ctl/src/key.cpp ctl/src/run.cpp ctl/src/set.cpp ctl/src/set_value.cpp ctl/src/wish.cpp ctl/src/words.cpp)
  target_include_directories(tpp_firmware_ctl PUBLIC ctl/include "${TPP_REPO_ROOT}")
  target_compile_features(tpp_firmware_ctl PUBLIC cxx_std_20)
  target_link_libraries(tpp_firmware_ctl PUBLIC tpp_link_cpp tpp_link_conn tpp_link_serial tpp_link_nanopb tpp_link PRIVATE tpp_firmware_warnings)
  add_library(tpp::firmware_ctl ALIAS tpp_firmware_ctl)
  if(TARGET tpp_firmware_crypto) # a build with Link's protection: the client takes --key-file
    target_link_libraries(tpp_firmware_ctl PUBLIC tpp_firmware_crypto)
    target_compile_definitions(tpp_firmware_ctl PUBLIC TPP_CTL_ENCRYPTION=1)
  endif()
endif()

# The simulated chip: tpp/hw.h on a computer, and tpp/hw_sim.hpp for a test to look at it.
add_library(tpp_firmware_hw_sim STATIC hw/sim/src/pins.cpp hw/sim/src/chip.cpp hw/sim/src/rgb.cpp hw/sim/src/analog.cpp hw/sim/src/store.cpp hw/sim/src/identity.cpp)
target_include_directories(tpp_firmware_hw_sim PUBLIC hw/sim/include PRIVATE hw/sim/src)
target_include_directories(tpp_firmware_hw_sim PUBLIC include)
target_link_libraries(tpp_firmware_hw_sim PUBLIC tpp_link_headers PRIVATE tpp_firmware_warnings)
target_compile_options(tpp_firmware_hw_sim PRIVATE -fno-exceptions -fno-rtti)
add_library(tpp::firmware_hw_sim ALIAS tpp_firmware_hw_sim)
# A linker that reads its libraries once, as GNU ld does, needs the simulated chip AFTER the library that calls tpp_hw_*, whatever order a project names the two in.
# A program that brings its own tpp_hw_* functions keeps them: nothing is taken from an archive for a name that is already defined.
if(NOT CMAKE_CROSSCOMPILING AND NOT ESP_PLATFORM)
  target_link_libraries(tpp_firmware INTERFACE tpp_firmware_hw_sim)
endif()

if(TPP_BUILD_TESTS)
  enable_testing()
  add_subdirectory(testing) # the support of every module's tests, and the header-alone compile; nothing when link has no OS port and no memory driver
  if(TARGET tpp_firmware_test_support)
    foreach(tpp_module IN LISTS TPP_FW_MODULES ITEMS crypto hw/sim hw/arduino)
      if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${tpp_module}/tests/CMakeLists.txt")
        add_subdirectory(${tpp_module}/tests)
      endif()
    endforeach()
  endif()
  # Checks of this member (they need bash, a C compiler and nm); the checks of the whole repository are in the root. check_headers.sh compiles the C headers of HEADERS and sweeps
  # every header of include/, with the include roots of link that USES_INCLUDES of checks.conf names; testing/CMakeLists.txt also compiles each C++ header alone.
  set(tpp_check_env "CC=${CMAKE_C_COMPILER}" "CXX=${CMAKE_CXX_COMPILER}")
  add_test(NAME firmware_headers_test COMMAND bash "${TPP_REPO_ROOT}/link/bazel/checks/check_headers.sh" firmware "${TPP_REPO_ROOT}")
  set_tests_properties(firmware_headers_test PROPERTIES ENVIRONMENT "${tpp_check_env}")
  add_test(NAME firmware_no_alloc COMMAND bash "${TPP_REPO_ROOT}/link/bazel/checks/check_no_alloc.sh" $<TARGET_FILE:tpp_firmware> $<TARGET_FILE:tpp_firmware_hw_sim>)
endif()
