# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The transports: memory (a pair in one process), udp and serial (a pty) for a computer, and what they share (the pump, the conn that the
# factories fill, the hand-over queue). Each driver library holds its factories (connect.c). Added from link/CMakeLists.txt after link/platforms. The libraries see only the
# public headers; the tests need googletest (the minigtest stand-in lacks some macros they use), so without it only the libraries are built.
# The drivers need the board of the build (tpp_link_board: its nonce source) and are left out for a board that link/platforms builds no OS part for.
function(tpp_link_driver name)
  cmake_parse_arguments(L "" "" "SOURCES;DEPS" ${ARGN})
  add_library(${name} STATIC ${L_SOURCES})
  target_include_directories(${name} PUBLIC "${TPP_REPO_ROOT}")
  target_link_libraries(${name} PUBLIC tpp_link_headers ${L_DEPS} PRIVATE tpp_link_warnings)
endfunction()

# The pump and the conn call the core, so they name it: the linker of GNU reads the libraries once, in order.
tpp_link_driver(tpp_link_shared SOURCES shared/pump.c DEPS tpp_link)
tpp_link_driver(tpp_link_conn SOURCES conn/conn.c conn/hooks.c conn/step.c DEPS tpp_link_shared tpp_link)
tpp_link_driver(tpp_link_handover SOURCES shared/handover.c) # no OS: a queue in caller memory, many producers, one consumer
# On a CPU without lock-free 32-bit atomics (Cortex-M0 and M0+, RISC-V without A) shared/critical.h chooses the lock variant of this source by itself and the program must link
# the platform's tpp_link_critical_enter and _leave (link/platforms/ports.md); nothing else of this file changes.
add_library(tpp::link_conn ALIAS tpp_link_conn)
if(TARGET tpp_link_board)
  tpp_link_driver(tpp_link_memory SOURCES memory/pair.c memory/queue.c memory/wait.c memory/connect.c DEPS tpp_link_conn tpp_link_board tpp_link_os)
  tpp_link_driver(tpp_link_udp SOURCES udp/udp.c udp/wait.c udp/connect.c DEPS tpp_link_conn tpp_link_board tpp_link_sockets tpp_link_os)
  # pty_master.c is the pty of the tests: the master side of a termios line, so only a computer has it.
  tpp_link_driver(tpp_link_serial SOURCES serial/pty.c serial/pty_io.c serial/connect.c DEPS tpp_link_conn tpp_link_board tpp_link_uart)
  if(TPP_LINK_BOARD STREQUAL "host")
    target_sources(tpp_link_serial PRIVATE serial/pty_master.c)
  endif()
  add_library(tpp::link_memory ALIAS tpp_link_memory)
  add_library(tpp::link_udp ALIAS tpp_link_udp)
  add_library(tpp::link_serial ALIAS tpp_link_serial)
endif()

# The tests of the connection and the factories use only what the stand-in offers (TEST and the EXPECT and ASSERT macros), so they always run.
if(TPP_BUILD_TESTS)
  find_package(Threads REQUIRED)
  tpp_link_host_test(handover_test shared/handover_test.cc tpp_link_handover Threads::Threads)
  tpp_link_host_test(handover_put2_test shared/handover_put2_test.cc tpp_link_handover Threads::Threads)
  tpp_link_host_test(handover_stress_test shared/handover_stress_test.cc tpp_link_handover Threads::Threads)
  # The lock variant on a computer, as Bazel's :handover_locked: the same source with TPP_LINK_HANDOVER_LOCK=1 and the double of shared/critical_host.c.
  tpp_link_driver(tpp_link_handover_locked SOURCES shared/handover.c shared/critical_host.c DEPS Threads::Threads)
  target_compile_definitions(tpp_link_handover_locked PUBLIC TPP_LINK_HANDOVER_LOCK=1)
  foreach(name handover_test handover_put2_test handover_stress_test handover_critical_test)
    tpp_link_host_test(locked_${name} shared/${name}.cc tpp_link_handover_locked Threads::Threads)
  endforeach()
  tpp_link_host_test(conn_test conn/conn_test.cc tpp_link_conn tpp_link)
  tpp_link_host_test(conn_hooks_test conn/hooks_test.cc tpp_link_conn tpp_link)
  tpp_link_host_test(conn_step_events_test conn/step_events_test.cc tpp_link_conn tpp_link)
  tpp_link_host_test(storage_test conn/storage_test.cc tpp_link_conn tpp_link_cpp tpp_link)
  tpp_link_host_test(conn_events_test conn/events_test.cc tpp_link_conn tpp_link_cpp tpp_link)
  tpp_link_host_test(conn_events_pair_test conn/events_pair_test.cc tpp_link_conn tpp_link_cpp tpp_link)
  if(TARGET tpp_link_board)
    tpp_link_host_test(conn_nonce_test conn/nonce_test.cc tpp_link_conn tpp_link_board tpp_link)
    tpp_link_host_test(memory_connect_test memory/connect_test.cc tpp_link_memory tpp_link)
    tpp_link_host_test(udp_connect_test udp/connect_test.cc tpp_link_udp tpp_link)
    tpp_link_host_test(udp_defaults_test udp/defaults_test.cc tpp_link_udp tpp_link)
    tpp_link_host_test(serial_connect_test serial/connect_test.cc tpp_link_serial tpp_link)
    tpp_link_host_test(udp_cut_test udp/cut_test.cc tpp_link_udp)
    tpp_link_host_test(udp_wait_test udp/wait_test.cc tpp_link_udp tpp_link_cpp tpp_link Threads::Threads)
    tpp_link_host_test(serial_wait_test serial/wait_test.cc tpp_link_serial tpp_link_cpp tpp_link Threads::Threads)
  endif()
endif()

if(TPP_BUILD_TESTS AND GTest_FOUND AND TARGET tpp_link_board)
  # Tests: name, source, libraries. The pump test supplies fake core entry points, so it links no core.
  tpp_link_host_test(pair_test memory/pair_test.cc tpp_link_memory)
  tpp_link_host_test(udp_test udp/udp_test.cc tpp_link_udp)
  tpp_link_host_test(pty_test serial/pty_test.cc tpp_link_serial)
  # The wake from outside (api.md section 7.2): the cases of conn/wake_cases.h over each transport; they use more of googletest than the stand-in has.
  tpp_link_host_test(udp_wake_test udp/wake_test.cc tpp_link_udp tpp_link_cpp tpp_link Threads::Threads)
  tpp_link_host_test(serial_wake_test serial/wake_test.cc tpp_link_serial tpp_link_cpp tpp_link Threads::Threads)
  tpp_link_host_test(memory_wake_test memory/wake_test.cc tpp_link_memory tpp_link_cpp tpp_link Threads::Threads)
  tpp_link_host_test(pump_test shared/pump_test.cc tpp_link_shared tpp_link_memory)
elseif(TPP_BUILD_TESTS AND NOT GTest_FOUND)
  message(STATUS "host tests: googletest not found, only the host libraries are built")
endif()
add_subdirectory(bluetooth) # the Bluetooth driver and its tests (peripheral role), with a CMakeLists.txt of its own
add_subdirectory(can) # the CAN binding (ISO-TP) and its tests over the simulated bus of link/platforms/stacks/can
add_subdirectory(mqtt) # the MQTT 5 binding, its rules and its tests (a scripted client port, and a broker program when TPP_MQTT_BROKER names one)
