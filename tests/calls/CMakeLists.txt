# Tests of calls (spec.md sections 7.3 to 7.6, 14.4 and 14.5). Included from the top CMakeLists.txt.
foreach(t callee_test cancel_wait_test caller_test clock_test jump_test loss_test mtu_test timers_test)
  add_executable(calls_${t} ${t}.cc)
  target_include_directories(calls_${t} PRIVATE "${PROJECT_SOURCE_DIR}")
  target_compile_options(calls_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(calls_${t} PRIVATE tpp_link ${tpp_gtest} tpp_warnings)
  add_test(NAME calls_${t} COMMAND calls_${t})
endforeach()
