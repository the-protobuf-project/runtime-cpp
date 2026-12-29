# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Tests of the receive pipeline, the handshake, the scheduler and the timers. Added from link/tests/CMakeLists.txt when TPP_BUILD_TESTS is on.
# With -DTPP_LINK_STREAM=OFF stream_test (only about the stream binding) is not registered.
set(tpp_session_tests caps_test clock_test deinit_test hello_state_test hello_test edge_test forward_jump_calls_test forward_jump_test nonce_test order_test restart_test receive_test time_back_test timers_test)
if(TPP_LINK_STREAM)
  list(APPEND tpp_session_tests stream_test)
endif()
foreach(t IN LISTS tpp_session_tests)
  add_executable(session_${t} ${t}.cc)
  target_include_directories(session_${t} PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(session_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(session_${t} PRIVATE tpp_link ${tpp_gtest} tpp_link_warnings)
  add_test(NAME session_${t} COMMAND session_${t})
endforeach()
