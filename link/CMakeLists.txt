cmake_minimum_required(VERSION 3.20)

# The language standards live in bazel/language.bzl, the one place to change
# them. Read C_STD = "c11" and CXX_STD = "c++20" from there.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/bazel/language.bzl" tpp_language)
string(REGEX MATCH "C_STD = \"c([0-9]+)\"" _ "${tpp_language}")
set(TPP_C_STANDARD "${CMAKE_MATCH_1}")
string(REGEX MATCH "CXX_STD = \"c\\+\\+([0-9]+)\"" _ "${tpp_language}")
set(TPP_CXX_STANDARD "${CMAKE_MATCH_1}")
if(NOT TPP_C_STANDARD OR NOT TPP_CXX_STANDARD)
  message(FATAL_ERROR "cannot read C_STD and CXX_STD from bazel/language.bzl")
endif()

project(tpp_runtime_cpp VERSION 0.0.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD "${TPP_C_STANDARD}")
set(CMAKE_CXX_STANDARD "${TPP_CXX_STANDARD}")
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TPP_BUILD_TESTS "Build and register the tests" ON)

# -Werror only when this is the top-level project, so a newer compiler in a
# user's project cannot break their build.
if(PROJECT_IS_TOP_LEVEL)
  set(tpp_werror_default ON)
else()
  set(tpp_werror_default OFF)
endif()
option(TPP_WERROR "Treat warnings as errors" ${tpp_werror_default})

# The warning set of bazel/language.bzl.
add_library(tpp_warnings INTERFACE)
target_compile_options(tpp_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
if(TPP_WERROR)
  target_compile_options(tpp_warnings INTERFACE -Werror)
endif()

# With -DTPP_LINK_COUNTERS=OFF the vector tests (vec_<file>, tests/vec) are not registered: the vectors check the counters, so they could not pass
# (Bazel skips them the same way with --//src/tpp:counters=false). The harness self-tests and link_vectors_test (it only opens the files) stay.
option(TPP_LINK_COUNTERS "Keep the event counters in the link state (spec.md section 13)" ON)
# With -DTPP_LINK_CALLS=OFF the code of calls (REQUEST, REPLY, CANCEL) is left out: see TPP_LINK_CALLS in src/tpp/link/core/state.h. The tests that need calls are not registered.
option(TPP_LINK_CALLS "Keep calls (REQUEST, REPLY, CANCEL)" ON)
# With -DTPP_LINK_STREAM=OFF the code of the stream binding (COBS frame, frame splitter) is left out: see TPP_LINK_STREAM in state.h. The tests that need it are not registered.
option(TPP_LINK_STREAM "Keep the stream binding (COBS frame)" ON)
set(TPP_LINK_VECTORS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../link/vectors" CACHE PATH "Directory of the tpp_link *.linkvec test vectors")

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

# The public headers (api.md sections 2, 3 and 7) and the typed helpers; include "tpp/link.h".
add_library(tpp_link_headers INTERFACE)
target_include_directories(tpp_link_headers INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/src")
add_library(tpp_link_typed INTERFACE)
target_link_libraries(tpp_link_typed INTERFACE tpp_link_headers)

# One C library per module group, as in src/tpp/BUILD.bazel. The data modules never call the session.
function(tpp_core_group name)
  cmake_parse_arguments(G "" "" "SOURCES;DEPS" ${ARGN})
  add_library(${name} STATIC ${G_SOURCES})
  target_link_libraries(${name} PUBLIC ${G_DEPS} PRIVATE tpp_warnings)
endfunction()

# The internal state, its layout (the offsets and slot accessors are in layout.c) and the shared limits. TPP_LINK_COUNTERS is set for every dependent.
tpp_core_group(tpp_link_state SOURCES "${tpp_src}/link/core/layout.c" DEPS tpp_link_headers)
target_compile_definitions(tpp_link_state PUBLIC TPP_LINK_COUNTERS=${tpp_counters_value} TPP_LINK_CALLS=${tpp_calls_value} TPP_LINK_STREAM=${tpp_stream_value})

# The header-only C++20 layer (tpp/link.hpp). It reads link/core/state.h to size the state block at compile time, so it needs tpp_link_state.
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
          "${tpp_src}/link/core/chan_tx_ack.c" "${tpp_src}/link/core/chan_tx_build.c" "${tpp_src}/link/core/chan_tx_msg.c"
          "${tpp_src}/link/core/chan_tx_util.c" "${tpp_src}/link/core/messages.c"
          "${tpp_src}/link/core/messages_rx.c"
  DEPS tpp_link_events tpp_link_packet tpp_link_state)
tpp_core_group(tpp_link_session
  SOURCES "${tpp_src}/link/core/hello.c" "${tpp_src}/link/core/hello_rx.c" "${tpp_src}/link/core/hello_tx.c"
          "${tpp_src}/link/core/setup.c" "${tpp_src}/link/core/setup_ctl.c" "${tpp_src}/link/core/setup_rx.c"
  DEPS tpp_link_data tpp_link_events tpp_link_packet tpp_link_state)
tpp_core_group(tpp_link_io
  SOURCES "${tpp_src}/link/core/receive.c" "${tpp_src}/link/core/report.c" "${tpp_src}/link/core/rx_admit.c"
          "${tpp_src}/link/core/rx_data.c" "${tpp_src}/link/core/rx_stream.c" "${tpp_src}/link/core/sched_stream.c"
          "${tpp_src}/link/core/scheduler.c" "${tpp_src}/link/core/timers.c"
  DEPS tpp_link_data tpp_link_events tpp_link_frame tpp_link_packet tpp_link_session tpp_link_state)

# The core: the public entry points. Link this one.
tpp_core_group(tpp_link
  SOURCES "${tpp_src}/link/core/api.c" "${tpp_src}/link/core/api_cfg.c" "${tpp_src}/link/core/api_io.c"
          "${tpp_src}/link/core/api_msg.c"
  DEPS tpp_link_data tpp_link_events tpp_link_frame tpp_link_io tpp_link_packet tpp_link_session tpp_link_state)

if(TPP_BUILD_TESTS)
  enable_testing()

  # googletest when it is installed; otherwise a small stand-in that runs the same tests.
  find_package(GTest QUIET)
  if(GTest_FOUND)
    set(tpp_gtest GTest::gtest_main)
    message(STATUS "tests: googletest")
  else()
    add_library(tpp_minigtest STATIC tests/minigtest/gtest_main.cc)
    target_include_directories(tpp_minigtest PUBLIC tests/minigtest)
    set(tpp_gtest tpp_minigtest)
    message(STATUS "tests: googletest not found, using tests/minigtest")
  endif()

  foreach(t abi_test config_test validation_test lifecycle_test entry_test layout_test mtu_range_test)
    add_executable(${t} tests/${t}.cc)
    target_include_directories(${t} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
    target_link_libraries(${t} PRIVATE tpp_link tpp_link_typed ${tpp_gtest} tpp_warnings)
    add_test(NAME ${t} COMMAND ${t})
  endforeach()

  # The tpp_link dependency: every vector file opens and is not empty.
  file(GLOB tpp_vector_files "${TPP_LINK_VECTORS_DIR}/*.linkvec")
  if(tpp_vector_files)
    add_executable(link_vectors_test tests/link_vectors_test.cc)
    target_link_libraries(link_vectors_test PRIVATE tpp_warnings)
    add_test(NAME link_vectors_test COMMAND link_vectors_test ${tpp_vector_files})
  else()
    message(WARNING "no *.linkvec files in ${TPP_LINK_VECTORS_DIR}: link_vectors_test is not built")
  endif()

  add_subdirectory(tests/calls)
  add_subdirectory(tests/channel)
  add_subdirectory(tests/cpp)
  add_subdirectory(tests/frame)
  add_subdirectory(tests/messages)
  add_subdirectory(tests/packet)
  add_subdirectory(tests/session)
  add_subdirectory(tests/setup)
  add_subdirectory(tests/vec)
  add_subdirectory(host)
  add_subdirectory(fuzz)

  # Repository checks (they need bash, a C compiler and nm).
  set(tpp_check_env "CC=${CMAKE_C_COMPILER}" "CXX=${CMAKE_CXX_COMPILER}")
  add_test(NAME headers_test COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_headers.sh" "${CMAKE_CURRENT_SOURCE_DIR}")
  set_tests_properties(headers_test PROPERTIES ENVIRONMENT "${tpp_check_env}")
  add_test(NAME line_limit COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_line_limit.sh")
  add_test(NAME doc_comments COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_doc_comments.sh")
  add_test(NAME no_alloc COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_no_alloc.sh"
    $<TARGET_FILE:tpp_link> $<TARGET_FILE:tpp_link_io> $<TARGET_FILE:tpp_link_session> $<TARGET_FILE:tpp_link_data>
    $<TARGET_FILE:tpp_link_packet> $<TARGET_FILE:tpp_link_frame> $<TARGET_FILE:tpp_link_events>)
endif()
