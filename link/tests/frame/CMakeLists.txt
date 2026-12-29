# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Tests of the frame layer (CRC-32 and COBS). Added from link/tests/CMakeLists.txt when TPP_BUILD_TESTS is on.
# With -DTPP_LINK_STREAM=OFF cobs_test, cobs_zero_test and stream_test (COBS and the frame splitter) are not registered.
set(tpp_frame_tests crc32_test)
if(TPP_LINK_STREAM)
  list(APPEND tpp_frame_tests cobs_test cobs_zero_test stream_test)
endif()
foreach(t IN LISTS tpp_frame_tests)
  add_executable(frame_${t} ${t}.cc)
  target_include_directories(frame_${t} PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(frame_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(frame_${t} PRIVATE tpp_link_frame ${tpp_gtest} tpp_link_warnings)
  add_test(NAME frame_${t} COMMAND frame_${t})
endforeach()
