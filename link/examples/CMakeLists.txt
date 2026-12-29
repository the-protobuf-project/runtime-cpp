# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The examples: programs that exit with 0 when they worked, so ctest runs them too, once for each transport the example can pick (and, for the thermometer,
# once with the loop of the device on a thread of its own). The device's own source is thermometer/device.hpp, which examples/esp32s3 builds for the ESP32-S3.
if(TPP_LINK_CALLS)
  find_package(Threads REQUIRED)
  add_executable(thermometer thermometer.cc)
  target_include_directories(thermometer PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(thermometer PRIVATE -fno-exceptions -fno-rtti)
  target_link_libraries(thermometer PRIVATE tpp_link tpp_link_cpp tpp_link_udp tpp_link_memory tpp_link_os tpp_link_warnings Threads::Threads)
  if(TPP_BUILD_TESTS)
    add_test(NAME example_thermometer_udp COMMAND thermometer udp)
    add_test(NAME example_thermometer_memory COMMAND thermometer memory)
    add_test(NAME example_thermometer_loop COMMAND thermometer loop)
    # The loop of the device ends on an acknowledgement and a served call, in either order (the order that made the loop test flaky, fixed by hand).
    add_executable(thermometer_finish_test finish_test.cc)
    target_include_directories(thermometer_finish_test PRIVATE "${TPP_REPO_ROOT}")
    target_compile_options(thermometer_finish_test PRIVATE -fno-exceptions -fno-rtti)
    target_link_libraries(thermometer_finish_test PRIVATE tpp_link tpp_link_cpp tpp_link_memory tpp_link_os ${tpp_gtest} tpp_link_warnings)
    add_test(NAME example_thermometer_finish COMMAND thermometer_finish_test)
  endif()
endif()

# The three shapes of streaming calls, one short program each over a wire in memory (a test that each exits with 0).
if(TPP_LINK_STREAMING)
  foreach(name sum count double)
    add_executable(streams_${name} streams/${name}.cc)
    target_include_directories(streams_${name} PRIVATE "${TPP_REPO_ROOT}")
    target_compile_options(streams_${name} PRIVATE -fno-exceptions -fno-rtti)
    target_link_libraries(streams_${name} PRIVATE tpp_link tpp_link_cpp tpp_link_memory tpp_link_warnings)
    if(TPP_BUILD_TESTS)
      add_test(NAME example_streams_${name} COMMAND streams_${name})
    endif()
  endforeach()
endif()
