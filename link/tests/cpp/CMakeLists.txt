# Tests of the C++20 layer (tpp/link.hpp). Added from link/tests/CMakeLists.txt.
# With -DTPP_LINK_CALLS=OFF the tests that are only about calls are not registered.
set(tpp_cpp_tests fail_ok_test flow_test limits_test nonce_test open_test ports_test size_test stream_call_test stream_cancel_resume_test stream_done_test stream_edges_test stream_end_test stream_finish_ready_test stream_flow_test stream_raw_test stream_ready_caller_test stream_ready_test stream_window_test table_test topic_test)
if(TPP_LINK_CALLS)
  list(APPEND tpp_cpp_tests call_cancel_test call_test park_end_test park_test twoway_memory_test twoway_test)
  if(TPP_LINK_TRACE)
    list(APPEND tpp_cpp_tests trace_test)
  endif()
endif()
foreach(t IN LISTS tpp_cpp_tests)
  add_executable(cpp_${t} ${t}.cc)
  target_include_directories(cpp_${t} PRIVATE "${TPP_REPO_ROOT}" "${CMAKE_CURRENT_SOURCE_DIR}")
  target_compile_options(cpp_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
  target_link_libraries(cpp_${t} PRIVATE tpp_link_cpp tpp_link_memory tpp_link ${tpp_gtest} tpp_link_warnings)
  add_test(NAME cpp_${t} COMMAND cpp_${t})
endforeach()

# The device of api.md section 1.2: built, never run (it does not return).
add_executable(cpp_example_device example_device.cc)
target_include_directories(cpp_example_device PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(cpp_example_device PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
target_link_libraries(cpp_example_device PRIVATE tpp_link_cpp tpp_link tpp_link_warnings)
