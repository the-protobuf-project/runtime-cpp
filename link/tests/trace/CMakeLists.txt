# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Tests of call tracing (docs/tracing-tests.md). Added from link/tests/CMakeLists.txt; they need TPP_LINK_TRACE and TPP_LINK_CALLS.
if(TPP_LINK_TRACE AND TPP_LINK_CALLS)
  foreach(t codes_test guard_test mask_test payload_test ring_test scenario_test)
    add_executable(trace_${t} ${t}.cc)
    target_include_directories(trace_${t} PRIVATE "${TPP_REPO_ROOT}")
    target_compile_options(trace_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
    target_link_libraries(trace_${t} PRIVATE tpp_link ${tpp_gtest} tpp_link_warnings)
    add_test(NAME trace_${t} COMMAND trace_${t})
  endforeach()
endif()
