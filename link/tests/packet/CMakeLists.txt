# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Tests of the packet module. Added from link/tests/CMakeLists.txt when TPP_BUILD_TESTS is on.
foreach(t varint_test parse_test room_test drops_test head_test build_refused_test build_test random_test examples_test)
  add_executable(packet_${t} ${t}.cc)
  target_include_directories(packet_${t} PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(packet_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(packet_${t} PRIVATE tpp_link_packet tpp_link_frame ${tpp_gtest} tpp_link_warnings)
  add_test(NAME packet_${t} COMMAND packet_${t})
endforeach()
