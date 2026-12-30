# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Tests of the message layer (spec.md sections 5.4 step 8, 6.7, 7.3, 7.5, 9.2 and 9.3). Added from link/tests/CMakeLists.txt.
foreach(t deliver_ids_test deliver_test publish_test result_test status_test)
  add_executable(messages_${t} ${t}.cc)
  target_include_directories(messages_${t} PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(messages_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(messages_${t} PRIVATE tpp_link ${tpp_gtest} tpp_link_warnings)
  add_test(NAME messages_${t} COMMAND messages_${t})
endforeach()
