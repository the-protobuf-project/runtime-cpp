# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Tests of the SETUP exchange and the channel 0 opcodes. They share rig.h with tests/channel.
foreach(t peer_info_test ping_test refuse_test setup_test)
  add_executable(setup_${t} ${t}.cc)
  target_include_directories(setup_${t} PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(setup_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(setup_${t} PRIVATE tpp_link ${tpp_gtest} tpp_link_warnings)
  add_test(NAME setup_${t} COMMAND setup_${t})
endforeach()
