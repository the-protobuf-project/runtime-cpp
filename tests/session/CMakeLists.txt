# Tests of the receive pipeline, the handshake, the scheduler and the timers. Included from the top CMakeLists.txt when TPP_BUILD_TESTS is on.
foreach(t clock_test deinit_test hello_test edge_test restart_test receive_test stream_test timers_test)
  add_executable(session_${t} ${t}.cc)
  target_include_directories(session_${t} PRIVATE "${PROJECT_SOURCE_DIR}")
  target_compile_options(session_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(session_${t} PRIVATE tpp_link ${tpp_gtest} tpp_warnings)
  add_test(NAME session_${t} COMMAND session_${t})
endforeach()
