# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The MQTT 5 binding (spec.md section 4.7): the pure rules, the driver over an MQTT client port, the runner of the function cases of mqtt.linkvec and the tests. Added from
# link/drivers/CMakeLists.txt, which defines tpp_link_driver and tpp_link_conn. A build links the client of its stack (link/platforms/stacks/mqtt); the tests link the minimal client.
tpp_link_driver(tpp_link_mqtt_rules SOURCES src/rules.c) # the topic name, the parse of a topic name, the unit size, the in-flight limit: pure, no allocation, no port
if(TARGET tpp_link_board)
  tpp_link_driver(tpp_link_mqtt SOURCES src/connect.c src/link.c src/net.c src/net_links.c src/route.c src/setup.c src/subscribe.c DEPS tpp_link_mqtt_rules tpp_link_conn tpp_link_board tpp_link_mqtt_port)
  add_library(tpp::link_mqtt ALIAS tpp_link_mqtt)
endif()

if(TPP_BUILD_TESTS)
  # vec_run FILE runs the function lines of mqtt.linkvec against the rules; the test finds the file in TPP_LINK_VECTORS_DIR/pending (the link checkout next to this repository).
  # Without the file it prints a note and passes, as Bazel's vec_mqtt_test; TPP_LINK_REQUIRE=1 makes a missing file a failure.
  add_executable(mqtt_vec_run vectors/vec_run.cc)
  target_include_directories(mqtt_vec_run PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(mqtt_vec_run PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(mqtt_vec_run PRIVATE tpp_link_mqtt_rules tpp_link_warnings)
  add_test(NAME mqtt_vec_test COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/vectors/vec_mqtt_test.sh" $<TARGET_FILE:mqtt_vec_run>)
  set_tests_properties(mqtt_vec_test PROPERTIES ENVIRONMENT "TPP_MQTT_VECTORS=${TPP_LINK_VECTORS_DIR}/pending/mqtt.linkvec")
endif()

if(TPP_BUILD_TESTS AND GTest_FOUND AND TARGET tpp_link_mqtt)
  # The driver over a scripted client port, and the C++ face; no broker.
  foreach(name driver driver_codes driver_down driver_host)
    tpp_link_host_test(mqtt_${name}_test tests/${name}_test.cc tpp_link_mqtt tpp_link)
  endforeach()
  tpp_link_host_test(mqtt_cpp_test tests/cpp_test.cc tpp_link_mqtt tpp_link_cpp tpp_link)
  # The tests against a real broker on 127.0.0.1: TPP_MQTT_BROKER names the program (docs/mqtt.md section 6); unset, each says SKIPPED and passes.
  if(TARGET tpp_link_mqtt_client)
    foreach(name broker_session broker_limits broker_host broker_load)
      tpp_link_host_test(mqtt_${name}_test broker/${name}_test.cc tpp_link_mqtt tpp_link_mqtt_client tpp_link Threads::Threads)
    endforeach()
  endif()
endif()
