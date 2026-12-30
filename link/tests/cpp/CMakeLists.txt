# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Tests of the C++20 layer (tpp/link.hpp). Added from link/tests/CMakeLists.txt.
# With -DTPP_LINK_CALLS=OFF the tests that are only about calls are not registered.
# Each test is FOLDER/NAME (call/, stream/, api/); the program is cpp_NAME.
set(tpp_cpp_tests call/fail_ok_test call/reason_test api/flow_test api/limits_test api/nonce_test api/open_test api/ports_test api/size_test api/table_test api/topic_test)
foreach(t call cancel_resume done edges end finish_ready flow raw ready_caller ready window)
  list(APPEND tpp_cpp_tests stream/stream_${t}_test)
endforeach()
if(TPP_LINK_CALLS)
  list(APPEND tpp_cpp_tests call/call_cancel_test call/call_test call/park_end_test call/park_test call/twoway_memory_test call/twoway_test)
  if(TPP_LINK_TRACE)
    list(APPEND tpp_cpp_tests api/trace_test)
  endif()
endif()
foreach(tpp_path IN LISTS tpp_cpp_tests)
  get_filename_component(t "${tpp_path}" NAME)
  add_executable(cpp_${t} ${tpp_path}.cc)
  target_include_directories(cpp_${t} PRIVATE "${TPP_REPO_ROOT}" "${CMAKE_CURRENT_SOURCE_DIR}")
  target_compile_options(cpp_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
  target_link_libraries(cpp_${t} PRIVATE tpp_link_cpp tpp_link_memory tpp_link ${tpp_gtest} tpp_link_warnings)
  add_test(NAME cpp_${t} COMMAND cpp_${t})
endforeach()

# The device of api.md section 1.2: built, never run (it does not return).
add_executable(cpp_example_device rig/example_device.cc)
target_include_directories(cpp_example_device PRIVATE "${TPP_REPO_ROOT}" "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(cpp_example_device PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
target_link_libraries(cpp_example_device PRIVATE tpp_link_cpp tpp_link tpp_link_warnings)
