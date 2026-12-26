# Tests of calls (spec.md sections 7.3 to 7.6, 14.4 and 14.5). Included from the top CMakeLists.txt.
# With -DTPP_LINK_CALLS=OFF only clock_test and off_test (what happens when calls are left out) are registered: the others need calls.
set(tpp_calls_tests clock_test off_test)
if(TPP_LINK_CALLS)
  list(APPEND tpp_calls_tests callee_test cancel_order_test cancel_wait_test caller_test first_packet_test jump_test lose_order_test loss_test mtu_test timers_test)
endif()
foreach(t IN LISTS tpp_calls_tests)
  add_executable(calls_${t} ${t}.cc)
  target_include_directories(calls_${t} PRIVATE "${PROJECT_SOURCE_DIR}")
  target_compile_options(calls_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(calls_${t} PRIVATE tpp_link ${tpp_gtest} tpp_warnings)
  add_test(NAME calls_${t} COMMAND calls_${t})
endforeach()
