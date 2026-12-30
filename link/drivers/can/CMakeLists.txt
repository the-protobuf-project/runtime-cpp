# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The CAN binding (spec.md section 4.8): the ISO-TP engine, the driver over a CAN port, the runner of the function cases of can.linkvec, and the tests over the simulated bus
# (link/platforms/stacks/can/sim). Added from link/drivers/CMakeLists.txt, which defines tpp_link_driver and tpp_link_conn. The binding needs no OS and no board. A build links
# the port of its stack (a controller, source only: link/platforms/ports.md); the tests link the simulated bus.
tpp_link_driver(tpp_link_isotp SOURCES src/config.c src/frames.c src/rx.c src/tx.c) # the engine: split, reassembly, flow control, the timers; pure, no allocation, no port
tpp_link_driver(tpp_link_can SOURCES src/connect.c src/engine.c src/hand.c src/offer.c src/out.c DEPS tpp_link_isotp tpp_link_conn tpp_link_can_port)
add_library(tpp::link_can ALIAS tpp_link_can)

if(TPP_BUILD_TESTS)
  # vec_run FILE runs the function lines of a linkvec file of the CAN binding against the engine; the test finds the file in TPP_LINK_VECTORS_DIR/pending (the link checkout
  # next to this repository). Without the file it prints a note and passes, as Bazel's vec_can_test; TPP_LINK_REQUIRE=1 makes a missing file a failure.
  add_executable(can_vec_run vectors/vec_flow.cc vectors/vec_run.cc)
  target_include_directories(can_vec_run PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(can_vec_run PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(can_vec_run PRIVATE tpp_link_isotp tpp_link_warnings)
  add_test(NAME can_vec_test COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/vectors/vec_can_test.sh" $<TARGET_FILE:can_vec_run>)
  set_tests_properties(can_vec_test PROPERTIES ENVIRONMENT "TPP_CAN_VECTORS=${TPP_LINK_VECTORS_DIR}/pending/can.linkvec")

  # Two links over the simulated bus: a session, a publish, a call and a long message, as classic and as FD frames; then the faults (a stream, lost frames, bus-off and its
  # recovery, two links on one bus, 2,000 messages over a lossy bus).
  tpp_link_host_test(can_session_test tests/session_test.cc tpp_link_can tpp_link_can_sim tpp_link)
  tpp_link_host_test(can_fault_test tests/fault_test.cc tpp_link_can tpp_link_can_sim tpp_link)
  if(TARGET tpp_link_can_udp) # the test-only port over UDP on 127.0.0.1 (a computer's board only)
    tpp_link_host_test(can_udp_codec_test ../../platforms/stacks/can/udp/codec_test.cc tpp_link_can_udp)
    tpp_link_host_test(can_udp_port_test ../../platforms/stacks/can/udp/port_test.cc tpp_link_can_udp)
  endif()

  # The rules of 4.8 that need time or a port (STmin across a block boundary, the hand-over H), on the engine with no Link above it (tests/can_raw.hpp) and on two links; the cost of H
  # for a link that is busy in both directions prints a table.
  tpp_link_host_test(can_stmin_test tests/stmin_test.cc tpp_link_can tpp_link_can_sim tpp_link)
  tpp_link_host_test(can_handover_test tests/handover_test.cc tpp_link_can tpp_link_can_sim tpp_link)
  # A write that the port refuses: a scripted port for each case (tests/refused_test.cc and tests/refused_fc_test.cc define the port functions themselves, so they link no simulated bus), and
  # the simulated bus with a transmit queue that stays full.
  tpp_link_host_test(can_refused_test tests/refused_test.cc tpp_link_can tpp_link)
  tpp_link_host_test(can_handover_order_test tests/handover_order_test.cc tpp_link_can tpp_link)
  tpp_link_host_test(can_refused_fc_test tests/refused_fc_test.cc tpp_link_can tpp_link)
  tpp_link_host_test(can_refused_bus_test tests/refused_bus_test.cc tpp_link_can tpp_link_can_sim tpp_link)
  tpp_link_host_test(can_handover_measure_test tests/handover_measure_test.cc tpp_link_can tpp_link_can_sim tpp_link)
endif()
