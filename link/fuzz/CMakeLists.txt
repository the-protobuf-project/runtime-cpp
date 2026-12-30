# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Fuzz targets, host side: the checks and the standalone drivers (no libFuzzer; the libFuzzer targets are Bazel's cc_fuzz_test,
# see BUILD.bazel). Added from link/tests/CMakeLists.txt when TPP_BUILD_TESTS is on: add_subdirectory(fuzz).
add_library(fuzz_checks STATIC
  stream/cobs_check.cc common/fuzz_util.cc packet/packet_build_check.cc packet/packet_head_check.cc packet/packet_parse_check.cc stream/stream_check.cc
  reassembly/reassembly_packets.cc reassembly/reassembly_seeds.cc reassembly/reassembly_wire.cc)
add_library(fuzz_inputs STATIC common/examples.cc common/inputs.cc)
# The reassembly checks use the public API of the core only (tpp/link.h).
add_library(fuzz_reassembly STATIC
  reassembly/reassembly_check.cc reassembly/reassembly_drain.cc reassembly/reassembly_input.cc reassembly/reassembly_link.cc reassembly/reassembly_model.cc reassembly/reassembly_script.cc reassembly/reassembly_steps.cc)
foreach(lib fuzz_checks fuzz_inputs fuzz_reassembly)
  target_include_directories(${lib} PUBLIC "${TPP_REPO_ROOT}")
  target_compile_options(${lib} PRIVATE -fno-exceptions -fno-rtti)
  target_link_libraries(${lib} PRIVATE tpp_link_warnings)
endforeach()
target_link_libraries(fuzz_checks PUBLIC tpp_link_packet tpp_link_frame)
target_link_libraries(fuzz_inputs PUBLIC fuzz_checks)
target_link_libraries(fuzz_reassembly PUBLIC fuzz_checks tpp_link)

foreach(t packet stream reassembly)
  add_executable(fuzz_${t}_driver common/driver.cc ${t}/${t}_fuzz.cc)
  target_compile_options(fuzz_${t}_driver PRIVATE -fno-exceptions -fno-rtti)
  target_link_libraries(fuzz_${t}_driver PRIVATE fuzz_inputs fuzz_checks tpp_link_warnings ${CMAKE_DL_LIBS})
  # With -DTPP_LINK_STREAM=OFF the stream and reassembly drivers are built but not registered: they need the stream binding.
  if(TPP_LINK_STREAM OR t STREQUAL "packet")
    add_test(NAME fuzz_${t}_driver COMMAND fuzz_${t}_driver --seed=1 --iterations=20000)
  endif()
endforeach()
target_compile_definitions(fuzz_stream_driver PRIVATE TPP_FUZZ_STREAM=1)
target_compile_definitions(fuzz_reassembly_driver PRIVATE TPP_FUZZ_REASSEMBLY=1)
target_link_libraries(fuzz_reassembly_driver PRIVATE fuzz_reassembly)
