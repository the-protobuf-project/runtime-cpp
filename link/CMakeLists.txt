cmake_minimum_required(VERSION 3.20)

# The language standards live in tools/bazel/language.bzl, the one place to change
# them. Read C_STD = "c11" and CXX_STD = "c++20" from there.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../tools/bazel/language.bzl" tpp_language)
string(REGEX MATCH "C_STD = \"c([0-9]+)\"" _ "${tpp_language}")
set(TPP_C_STANDARD "${CMAKE_MATCH_1}")
string(REGEX MATCH "CXX_STD = \"c\\+\\+([0-9]+)\"" _ "${tpp_language}")
set(TPP_CXX_STANDARD "${CMAKE_MATCH_1}")
if(NOT TPP_C_STANDARD OR NOT TPP_CXX_STANDARD)
  message(FATAL_ERROR "cannot read C_STD and CXX_STD from tools/bazel/language.bzl")
endif()

# The Link member: a CMake project of its own (cmake -S link) that the root CMakeLists.txt also adds. Its public
# targets are tpp::link (the C core), tpp::link_cpp, tpp::link_typed and the drivers tpp::link_memory, tpp::link_udp
# and tpp::link_serial, each with its Connect and Use factories, and tpp::link_conn that they share (the C++ side of the
# factories is header-only: link tpp::link_cpp too); the other tpp_link_* libraries are for the member itself.
project(tpp_link VERSION 0.0.0 LANGUAGES C CXX)

# The directory of the repository: the include root of the sources that include "link/tests/..." or "link/drivers/...".
get_filename_component(TPP_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

set(CMAKE_C_STANDARD "${TPP_C_STANDARD}")
set(CMAKE_CXX_STANDARD "${TPP_CXX_STANDARD}")
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TPP_BUILD_TESTS "Build and register the tests" ON)
# A googletest source tree (the folder with its CMakeLists.txt), built with the tests when no installed googletest is found: the tests of the Bluetooth driver, the pump and the
# transports need googletest, so without one of the two ctest runs fewer tests than Bazel does (for example Bazel's own copy: its repository cache holds a source tree).
set(TPP_GOOGLETEST_DIR "" CACHE PATH "A googletest source tree to build when googletest is not installed")

# -Werror only when this is the top-level project (the root CMakeLists.txt sets the option itself), so a newer
# compiler in a user's project cannot break their build.
if(PROJECT_IS_TOP_LEVEL)
  set(tpp_werror_default ON)
else()
  set(tpp_werror_default OFF)
endif()
option(TPP_WERROR "Treat warnings as errors" ${tpp_werror_default})

# The warning set of tools/bazel/language.bzl.
add_library(tpp_link_warnings INTERFACE)
target_compile_options(tpp_link_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
if(TPP_WERROR)
  target_compile_options(tpp_link_warnings INTERFACE -Werror)
endif()

# With -DTPP_LINK_COUNTERS=OFF the vector tests (vec_<file>, tests/vectors) are not registered: the vectors check the counters, so they could not pass
# (Bazel skips them the same way with --//link:counters=false); the harness self-tests and link_vectors_test stay.
option(TPP_LINK_COUNTERS "Keep the event counters in the link state (spec.md section 13)" ON)
# With -DTPP_LINK_CALLS=OFF the code of calls (REQUEST, REPLY, CANCEL) is left out: see TPP_LINK_CALLS in core/options.h. The tests that need calls are not registered.
option(TPP_LINK_CALLS "Keep calls (REQUEST, REPLY, CANCEL)" ON)
# With -DTPP_LINK_STREAM=OFF the stream binding (COBS frame, frame splitter) is left out (core/options.h); the tests that need it are not registered.
option(TPP_LINK_STREAM "Keep the stream binding (COBS frame)" ON)
# With -DTPP_LINK_STREAMING=OFF streaming calls (ITEM, END, RITEM, GRANT, RGRANT) are left out: see core/options.h. It needs calls (OFF with CALLS=OFF).
option(TPP_LINK_STREAMING "Keep streaming calls (ITEM, END, RITEM, GRANT, RGRANT; needs calls)" ON)
if(NOT TPP_LINK_CALLS)
  set(TPP_LINK_STREAMING OFF)
endif()
# With -DTPP_LINK_SECURITY=ON the core has Link's own protection (spec.md sections 3.7 and 10, docs/security.md); it is OFF by default and the core is then what it was.
# WARNING: independent review needed (spec.md section 10). The tests that need it are registered with it ON, and with TPP_MBEDTLS_DIR for the provider (see tests/security).
option(TPP_LINK_SECURITY "Add Link's own protection: the Noise handshake, SEALED packets and the replay window" OFF)
# The board of the build (api.md section 7.1): boards/<board>/board.cmake in link/platforms names the OS port and the sources. host (default) is a computer and
# builds the posix OS port, the host board and the drivers udp, serial and memory. With any other value only what needs no OS is built: the core, the conn
# layer, the hand-over queue and their tests (no drivers, no tests of the whole link, no benches, no examples, no fuzz targets: they run on a computer).
set(TPP_LINK_BOARD "host" CACHE STRING "The board: host (a computer), or another folder of link/platforms/boards")
set(TPP_LINK_VECTORS_DIR "${TPP_REPO_ROOT}/../link/vectors" CACHE PATH "Directory of the tpp_link *.linkvec test vectors")

set(tpp_src "${CMAKE_CURRENT_SOURCE_DIR}/src/tpp")
if(TPP_LINK_COUNTERS)
  set(tpp_counters_value 1)
else()
  set(tpp_counters_value 0)
endif()
if(TPP_LINK_CALLS)
  set(tpp_calls_value 1)
else()
  set(tpp_calls_value 0)
endif()
if(TPP_LINK_STREAM)
  set(tpp_stream_value 1)
else()
  set(tpp_stream_value 0)
endif()
set(tpp_streaming_value 0)
if(TPP_LINK_STREAMING)
  set(tpp_streaming_value 1)
endif()
set(tpp_security_value 0)
if(TPP_LINK_SECURITY)
  set(tpp_security_value 1)
endif()

# The public headers (api.md sections 2, 3 and 7) and the typed helpers; include "tpp/link.h".
add_library(tpp_link_headers INTERFACE)
target_include_directories(tpp_link_headers INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")
add_library(tpp_link_typed INTERFACE)
target_link_libraries(tpp_link_typed INTERFACE tpp_link_headers)

# One C library per module group, as in link/BUILD.bazel. The data modules never call the session.
function(tpp_core_group name)
  cmake_parse_arguments(G "" "" "SOURCES;DEPS" ${ARGN})
  add_library(${name} STATIC ${G_SOURCES})
  target_link_libraries(${name} PUBLIC ${G_DEPS} PRIVATE tpp_link_warnings)
endfunction()

# The internal state, its layout (the offsets and slot accessors are in layout.c) and the shared limits. TPP_LINK_COUNTERS is set for every dependent.
tpp_core_group(tpp_link_state SOURCES "${tpp_src}/link/core/layout.c" DEPS tpp_link_headers)
target_include_directories(tpp_link_state PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(tpp_link_state PUBLIC TPP_LINK_COUNTERS=${tpp_counters_value} TPP_LINK_CALLS=${tpp_calls_value} TPP_LINK_STREAM=${tpp_stream_value} TPP_LINK_STREAMING=${tpp_streaming_value} TPP_LINK_SECURITY=${tpp_security_value})

# The header-only C++20 layer (tpp/link.hpp): it reads core/state.h to size the state block at compile time, so it needs tpp_link_state.
add_library(tpp_link_cpp INTERFACE)
target_compile_features(tpp_link_cpp INTERFACE cxx_std_20)
target_link_libraries(tpp_link_cpp INTERFACE tpp_link_headers tpp_link_state)

tpp_core_group(tpp_link_events SOURCES "${tpp_src}/link/core/events.c" DEPS tpp_link_state)
tpp_core_group(tpp_link_frame SOURCES "${tpp_src}/link/frame/cobs.c" "${tpp_src}/link/frame/crc32.c" DEPS tpp_link_state)
tpp_core_group(tpp_link_packet
  SOURCES "${tpp_src}/link/core/packet.c" "${tpp_src}/link/core/packet_parse.c" "${tpp_src}/link/core/packet_put.c"
  DEPS tpp_link_events tpp_link_state)
tpp_core_group(tpp_link_data
  SOURCES "${tpp_src}/link/core/calls_in.c" "${tpp_src}/link/core/calls_in_end.c" "${tpp_src}/link/core/calls_off.c" "${tpp_src}/link/core/calls_out.c"
          "${tpp_src}/link/core/calls_out_end.c" "${tpp_src}/link/core/calls_out_rx.c" "${tpp_src}/link/core/calls_out_tab.c"
          "${tpp_src}/link/core/chan_rx.c"
          "${tpp_src}/link/core/chan_rx_frag.c" "${tpp_src}/link/core/chan_rx_slot.c" "${tpp_src}/link/core/chan_tx.c"
          "${tpp_src}/link/core/chan_tx_ack.c" "${tpp_src}/link/core/chan_tx_build.c" "${tpp_src}/link/core/chan_tx_entry.c"
          "${tpp_src}/link/core/chan_tx_msg.c" "${tpp_src}/link/core/chan_tx_util.c" "${tpp_src}/link/core/messages.c"
          "${tpp_src}/link/core/messages_rx.c" "${tpp_src}/link/core/strm_done.c" "${tpp_src}/link/core/strm_flush.c"
          "${tpp_src}/link/core/strm_rx.c" "${tpp_src}/link/core/strm_send.c" "${tpp_src}/link/core/strm_tab.c"
  DEPS tpp_link_events tpp_link_packet tpp_link_state)
# Link's own protection: every file is empty unless TPP_LINK_SECURITY is ON.
tpp_core_group(tpp_link_security
  SOURCES "${tpp_src}/link/security/handshake.c" "${tpp_src}/link/security/hs_msg.c" "${tpp_src}/link/security/noise.c" "${tpp_src}/link/security/noise_msg.c"
          "${tpp_src}/link/security/sec_enable.c" "${tpp_src}/link/security/sec_rx.c" "${tpp_src}/link/security/sec_tx.c"
  DEPS tpp_link_data tpp_link_events tpp_link_packet tpp_link_state)
tpp_core_group(tpp_link_session
  SOURCES "${tpp_src}/link/core/hello.c" "${tpp_src}/link/core/hello_rx.c" "${tpp_src}/link/core/hello_tx.c"
          "${tpp_src}/link/core/setup.c" "${tpp_src}/link/core/setup_ctl.c" "${tpp_src}/link/core/setup_rx.c"
  DEPS tpp_link_data tpp_link_events tpp_link_packet tpp_link_security tpp_link_state)
tpp_core_group(tpp_link_io
  SOURCES "${tpp_src}/link/core/receive.c" "${tpp_src}/link/core/report.c" "${tpp_src}/link/core/rx_admit.c"
          "${tpp_src}/link/core/rx_data.c" "${tpp_src}/link/core/rx_sealed.c" "${tpp_src}/link/core/rx_stream.c" "${tpp_src}/link/core/sched_stream.c"
          "${tpp_src}/link/core/scheduler.c" "${tpp_src}/link/core/timers.c"
  DEPS tpp_link_data tpp_link_events tpp_link_frame tpp_link_packet tpp_link_security tpp_link_session tpp_link_state)

# The core: the public entry points. Link this one.
tpp_core_group(tpp_link
  SOURCES "${tpp_src}/link/core/api.c" "${tpp_src}/link/core/api_cfg.c" "${tpp_src}/link/core/api_io.c"
          "${tpp_src}/link/core/api_msg.c" "${tpp_src}/link/core/api_strm.c"
  DEPS tpp_link_data tpp_link_events tpp_link_frame tpp_link_io tpp_link_packet tpp_link_security tpp_link_session tpp_link_state)
add_subdirectory(hub) # tpp::link_hub: several services on one link, outside the core
add_library(tpp::link ALIAS tpp_link) # the names an application uses, in the namespace of the runtime
add_library(tpp::link_cpp ALIAS tpp_link_cpp)
add_library(tpp::link_typed ALIAS tpp_link_typed)

if(TPP_BUILD_TESTS)
  enable_testing()

  # googletest when it is installed; otherwise a small stand-in that runs the same tests.
  find_package(GTest QUIET)
  if(NOT GTest_FOUND AND TPP_GOOGLETEST_DIR)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    add_subdirectory("${TPP_GOOGLETEST_DIR}" googletest EXCLUDE_FROM_ALL)
    set(GTest_FOUND TRUE)
  endif()
  if(GTest_FOUND)
    set(tpp_gtest GTest::gtest_main)
    message(STATUS "tests: googletest")
  else()
    add_library(tpp_link_minigtest STATIC tests/minigtest/gtest_main.cc)
    target_include_directories(tpp_link_minigtest PUBLIC tests/minigtest)
    set(tpp_gtest tpp_link_minigtest)
    message(STATUS "tests: googletest not found, using tests/minigtest")
  endif()

  # A host test (the transports, the bad link, the pump): host_NAME, built with the drivers' libraries. The minigtest
  # stand-in lacks some macros these use, so they need googletest.
  function(tpp_link_host_test name src)
    add_executable(host_${name} ${src})
    target_include_directories(host_${name} PRIVATE "${TPP_REPO_ROOT}")
    target_compile_options(host_${name} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
    target_link_libraries(host_${name} PRIVATE ${ARGN} ${tpp_gtest} tpp_link_warnings)
    add_test(NAME host_${name} COMMAND host_${name})
  endfunction()
endif()
add_subdirectory(platforms)
add_subdirectory(drivers)
add_subdirectory(adapters/nanopb) # tpp::link_nanopb, only when TPP_NANOPB_DIR names a nanopb folder: the codecs of nanopb's messages, outside the core
if(TARGET tpp_link_board) # a board with an OS port and drivers: everything below uses the drivers of a computer
  add_subdirectory(benches)
  add_subdirectory(examples)
endif()

if(TPP_BUILD_TESTS)
  if(TARGET tpp_link_board)
    add_subdirectory(tests)
    add_subdirectory(fuzz)
  endif()

  # Checks of this member (they need bash, a C compiler and nm); the checks of the whole repository are in the root.
  set(tpp_check_env "CC=${CMAKE_C_COMPILER}" "CXX=${CMAKE_CXX_COMPILER}")
  add_test(NAME headers_test COMMAND bash "${TPP_REPO_ROOT}/tools/check_headers.sh" link "${TPP_REPO_ROOT}")
  set_tests_properties(headers_test PROPERTIES ENVIRONMENT "${tpp_check_env}")
  add_test(NAME no_alloc COMMAND bash "${TPP_REPO_ROOT}/tools/check_no_alloc.sh"
    $<TARGET_FILE:tpp_link> $<TARGET_FILE:tpp_link_io> $<TARGET_FILE:tpp_link_session> $<TARGET_FILE:tpp_link_data>
    $<TARGET_FILE:tpp_link_packet> $<TARGET_FILE:tpp_link_frame> $<TARGET_FILE:tpp_link_events> $<TARGET_FILE:tpp_link_hub>)
endif()
