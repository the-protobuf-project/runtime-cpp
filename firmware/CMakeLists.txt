cmake_minimum_required(VERSION 3.20)

# The language standards live in tools/bazel/language.bzl, the one place to change them (as in link/CMakeLists.txt).
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../tools/bazel/language.bzl" tpp_language)
string(REGEX MATCH "C_STD = \"c([0-9]+)\"" _ "${tpp_language}")
set(TPP_C_STANDARD "${CMAKE_MATCH_1}")
string(REGEX MATCH "CXX_STD = \"c\\+\\+([0-9]+)\"" _ "${tpp_language}")
set(TPP_CXX_STANDARD "${CMAKE_MATCH_1}")
if(NOT TPP_C_STANDARD OR NOT TPP_CXX_STANDARD)
  message(FATAL_ERROR "cannot read C_STD and CXX_STD from tools/bazel/language.bzl")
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
add_library(tpp_firmware STATIC src/alarms.cpp src/analog_sensor.cpp src/counts.cpp src/dimmer.cpp src/life.cpp src/log_ring.cpp src/parts.cpp src/pin_desk.cpp src/pin_rules.cpp src/retained.cpp src/rgb_led.cpp src/runner.cpp src/runner_life.cpp src/wiring.cpp)
target_sources(tpp_firmware PRIVATE src/app_c.cpp src/app_c_parts.cpp src/app_c_remembered.cpp src/app_c_settings.cpp) # the C interface, tpp/firmware/app.h
target_sources(tpp_firmware PRIVATE src/claim.cpp src/claim_serve.cpp src/pin_memory.cpp src/runner_claim.cpp src/store.cpp)
target_sources(tpp_firmware PRIVATE src/pin_desk_analog.cpp src/settings.cpp src/settings_change.cpp src/settings_wire.cpp src/write_budget.cpp) # the analog and PWM pins of commands, the settings
target_sources(tpp_firmware PRIVATE src/fade.cpp src/holds.cpp src/kept.cpp src/transport.cpp) # smooth colours, hold times, values that come back after a power cut, USB or Bluetooth
target_include_directories(tpp_firmware PUBLIC include "${TPP_REPO_ROOT}")
target_compile_features(tpp_firmware PUBLIC cxx_std_20)
target_compile_options(tpp_firmware PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(tpp_firmware PUBLIC tpp_link_cpp tpp_link_conn tpp_link_handover tpp_link PRIVATE tpp_firmware_warnings)
if(TARGET tpp_link_os)
  target_link_libraries(tpp_firmware PUBLIC tpp_link_os) # the OS port of the board of the build (host: posix)
endif()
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
  add_library(tpp_firmware_ctl STATIC ctl/src/help.cpp ctl/src/json.cpp ctl/src/key.cpp ctl/src/run.cpp ctl/src/set.cpp ctl/src/wish.cpp ctl/src/words.cpp)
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
add_library(tpp_firmware_hw_sim STATIC hw/sim/pins.cpp hw/sim/chip.cpp hw/sim/rgb.cpp hw/sim/analog.cpp)
target_sources(tpp_firmware_hw_sim PRIVATE hw/sim/store.cpp)
target_include_directories(tpp_firmware_hw_sim PUBLIC hw/sim/include PRIVATE hw/sim)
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
  add_subdirectory(tests)
  # Checks of this member (they need bash, a C compiler and nm); the checks of the whole repository are in the root. The C++ headers include link's drivers, whose root
  # is the repository, so check_headers.sh (which has one include root) takes the C headers; tests/CMakeLists.txt compiles each C++ header alone.
  # hw.h includes link's tpp/link/codes.h, in link/include, and runner.hpp "link/drivers/conn/conn.hpp", from the root of the repository: check_headers.sh takes one
  # include root, so the compilers it is given are two small wrappers that add these two.
  foreach(tpp_lang C CXX)
    set(tpp_wrapper "${CMAKE_CURRENT_BINARY_DIR}/check_${tpp_lang}.sh")
    file(WRITE "${tpp_wrapper}" "#!/bin/sh\nexec \"${CMAKE_${tpp_lang}_COMPILER}\" -I\"${TPP_REPO_ROOT}/link/include\" -I\"${TPP_REPO_ROOT}\" \"$@\"\n")
    file(CHMOD "${tpp_wrapper}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
  endforeach()
  set(tpp_check_env "CC=${CMAKE_CURRENT_BINARY_DIR}/check_C.sh" "CXX=${CMAKE_CURRENT_BINARY_DIR}/check_CXX.sh")
  # The C++26 sweep of check_headers.sh names its own compilers: clang++, and a g++ of version 14 or later when there is one. They get the same two include roots.
  foreach(tpp_cxx clang++ g++-15 g++-14 g++)
    find_program(tpp_found_cxx NAMES ${tpp_cxx} NO_CACHE)
    if(NOT tpp_found_cxx)
      continue()
    endif()
    set(tpp_variable CXX26)
    if(NOT tpp_cxx STREQUAL "clang++")
      execute_process(COMMAND "${tpp_found_cxx}" --version OUTPUT_VARIABLE tpp_cxx_says ERROR_QUIET)
      execute_process(COMMAND "${tpp_found_cxx}" -dumpversion OUTPUT_VARIABLE tpp_cxx_version ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
      if(tpp_cxx_says MATCHES "clang" OR tpp_cxx_version VERSION_LESS 14 OR tpp_check_env MATCHES "TPP_GXX") # the g++ of macOS is clang
        unset(tpp_found_cxx)
        continue()
      endif()
      set(tpp_variable TPP_GXX)
    endif()
    set(tpp_wrapper "${CMAKE_CURRENT_BINARY_DIR}/check_${tpp_variable}.sh")
    file(WRITE "${tpp_wrapper}" "#!/bin/sh\nexec \"${tpp_found_cxx}\" -I\"${TPP_REPO_ROOT}/link/include\" -I\"${TPP_REPO_ROOT}\" \"$@\"\n")
    file(CHMOD "${tpp_wrapper}" PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    list(APPEND tpp_check_env "${tpp_variable}=${tpp_wrapper}")
    unset(tpp_found_cxx)
  endforeach()
  add_test(NAME firmware_headers_test COMMAND bash "${TPP_REPO_ROOT}/tools/check_headers.sh" firmware "${TPP_REPO_ROOT}")
  set_tests_properties(firmware_headers_test PROPERTIES ENVIRONMENT "${tpp_check_env}")
  add_test(NAME firmware_no_alloc COMMAND bash "${TPP_REPO_ROOT}/tools/check_no_alloc.sh" $<TARGET_FILE:tpp_firmware> $<TARGET_FILE:tpp_firmware_hw_sim>)
endif()
