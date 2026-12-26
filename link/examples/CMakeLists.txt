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
  endif()
endif()
