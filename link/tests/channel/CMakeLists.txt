# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Tests of the channel layer. They link a fake message layer (fake_messages.cc) in place of messages.c.
foreach(t continuation_test first_packet_test progress_test receive_test send_busy_test send_test slot_test timer_retransmit_test timer_test)
  add_executable(channel_${t} ${t}.cc fake_messages.cc)
  target_include_directories(channel_${t} PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(channel_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(channel_${t} PRIVATE tpp_link ${tpp_gtest} tpp_link_warnings)
  add_test(NAME channel_${t} COMMAND channel_${t})
endforeach()
