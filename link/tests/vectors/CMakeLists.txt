# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The harness that runs the shared linkvec vectors against the C core (same targets as BUILD.bazel).
# Added from link/CMakeLists.txt inside "if(TPP_BUILD_TESTS)": tpp_link_warnings, tpp_link, tpp_link_frame, tpp_link_headers,
# ${tpp_gtest} and TPP_LINK_VECTORS_DIR are defined there.

option(TPP_VEC_RUN_VECTORS "Register one test per vector file against the core (the core passes them all)" ON)

# The vector files that get a test each: the list of vectors.bzl, the one place.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/vectors.bzl" tpp_vec_bzl)
string(REGEX MATCH "VECTOR_FILES = \\[([^]]*)\\]" tpp_vec_list_text "${tpp_vec_bzl}")
string(REGEX MATCHALL "\"[a-z0-9_]+\\.linkvec\"" tpp_vec_quoted "${CMAKE_MATCH_1}")
set(tpp_vec_names "")
foreach(q IN LISTS tpp_vec_quoted)
  string(REPLACE "\"" "" n "${q}")
  list(APPEND tpp_vec_names "${n}")
endforeach()
file(GLOB tpp_vec_paths "${TPP_LINK_VECTORS_DIR}/*.linkvec")
list(JOIN tpp_vec_paths " " tpp_vec_files)
list(JOIN tpp_vec_names " " tpp_vec_listed)
string(REGEX MATCH "NOT_RUN = \\[([^]]*)\\]" tpp_vec_not_run_text "${tpp_vec_bzl}")
string(REGEX MATCHALL "[a-z0-9_]+\\.linkvec" tpp_vec_not_run "${CMAKE_MATCH_1}")
list(JOIN tpp_vec_not_run " " tpp_vec_not_run)

set(tpp_vec_flags $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)

# Parser, runner and function cases; needs only the public headers.
add_library(linkvec STATIC
  parser/bytes.cc runner/counters.cc harness/driver.cc harness/funcs.cc harness/links.cc parser/names.cc parser/parser.cc parser/parser_lines.cc runner/record.cc runner/runner.cc runner/runner_cb.cc
  runner/runner_check.cc runner/runner_do.cc runner/runner_fail.cc runner/runner_sec.cc runner/runner_send.cc runner/runner_strm.cc harness/sec_harness.cc parser/step_parse.cc parser/step_spec.cc)
target_include_directories(linkvec PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${TPP_REPO_ROOT}") # the sources include each other from the root (link/tests/vectors/...)
target_compile_options(linkvec PRIVATE ${tpp_vec_flags})
target_link_libraries(linkvec PUBLIC tpp_link_headers PRIVATE tpp_link_warnings)

# The frame functions of the core as a FrameApi table.
add_library(linkvec_real STATIC harness/frame_real.cc)
target_compile_options(linkvec_real PRIVATE ${tpp_vec_flags})
target_link_libraries(linkvec_real PUBLIC linkvec tpp_link_frame PRIVATE tpp_link_warnings)

# linkvec_run FILE [CASE]: PASS or FAIL per case, exit 1 on any failure.
add_executable(linkvec_run harness/linkvec_run.cc)
target_compile_options(linkvec_run PRIVATE ${tpp_vec_flags})
target_link_libraries(linkvec_run PRIVATE linkvec linkvec_real tpp_link tpp_link_warnings)

# A scriptable stand-in for the C API and an independent CRC and COBS, for the self-tests of the runner. Objects and not an archive: linkvec calls the C API, so an archive
# before it would be read too early by the linker of GNU.
add_library(linkvec_fake OBJECT harness/fake_core.cc harness/fake_link.cc harness/fake_frame.cc)
target_compile_options(linkvec_fake PRIVATE ${tpp_vec_flags})
target_link_libraries(linkvec_fake PUBLIC linkvec PRIVATE tpp_link_warnings)

foreach(t parser_test runner_selftest funcs_selftest)
  if(t STREQUAL "runner_selftest")
    add_executable(${t} selftest/runner_selftest.cc selftest/runner_selftest2.cc selftest/runner_selftest3.cc)
  elseif(t STREQUAL "parser_test")
    add_executable(${t} parser/parser_test.cc parser/parser_files_test.cc)
  else()
    add_executable(${t} selftest/${t}.cc)
  endif()
  target_compile_options(${t} PRIVATE ${tpp_vec_flags})
  target_link_libraries(${t} PRIVATE linkvec_fake ${tpp_gtest} tpp_link_warnings)
  add_test(NAME vec_${t} COMMAND ${t})
  set_tests_properties(vec_${t} PROPERTIES ENVIRONMENT "LINKVEC_FILES=${tpp_vec_files};LINKVEC_LISTED=${tpp_vec_listed};LINKVEC_NOT_RUN=${tpp_vec_not_run}")
endforeach()

# One test per vector file against the real core: on by default, like //link/tests/vectors:vec_* in Bazel; -DTPP_VEC_RUN_VECTORS=OFF leaves them out, and so
# does -DTPP_LINK_COUNTERS=OFF (the vectors check the counters; Bazel skips them with --//link:counters=false).
# The files of needs.bzl (the same lists as Bazel) are also left out when the option they need is off.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/needs.bzl" tpp_vec_needs)
foreach(feature CALLS STREAM STREAMING SECURITY)
  set(tpp_vec_needs_${feature} "")
  if(tpp_vec_needs MATCHES "NEEDS_${feature} = \\[([^]]*)\\]")
    string(REGEX MATCHALL "[a-z0-9_]+\\.linkvec" tpp_vec_needs_${feature} "${CMAKE_MATCH_1}")
  endif()
endforeach()
if(TPP_VEC_RUN_VECTORS AND TPP_LINK_COUNTERS)
  foreach(n IN LISTS tpp_vec_names)
    string(REPLACE ".linkvec" "" stem "${n}")
    if((n IN_LIST tpp_vec_needs_CALLS AND NOT TPP_LINK_CALLS) OR (n IN_LIST tpp_vec_needs_STREAM AND NOT TPP_LINK_STREAM) OR
       (n IN_LIST tpp_vec_needs_STREAMING AND NOT TPP_LINK_STREAMING) OR (n IN_LIST tpp_vec_needs_SECURITY AND NOT TPP_LINK_SECURITY))
      message(STATUS "vec_${stem}: not registered, it needs a feature that is built out")
    else()
      add_test(NAME vec_${stem} COMMAND linkvec_run "${TPP_LINK_VECTORS_DIR}/${n}")
    endif()
  endforeach()
endif()
