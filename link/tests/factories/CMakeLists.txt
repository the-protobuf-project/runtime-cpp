# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The factories of udp, serial and memory over two links (Bazel: //link/tests/factories), what they do with a nonce source and what udp::Connect does by default. Added from link/tests/CMakeLists.txt.
foreach(t factories_test nonce_test udp_test)
  add_executable(${t} ${t}.cc)
  target_include_directories(${t} PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(${t} PRIVATE -fno-exceptions -fno-rtti)
  target_link_libraries(${t} PRIVATE tpp_link_cpp tpp_link_udp tpp_link_serial tpp_link_memory tpp_link ${tpp_gtest} tpp_link_warnings)
  add_test(NAME ${t} COMMAND ${t})
endforeach()
