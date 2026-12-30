# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The Bluetooth driver (peripheral role): the portable binding, a stub port, and with googletest the fake stack and the tests. Added from link/drivers/CMakeLists.txt.
# A stack's own port (NimBLE, BTstack, Zephyr) is a library with the functions of port.h that a device's program links instead of the stub. The binding needs the
# OS port and the board of the build, so a board without them builds none of this.
# What the ports of the stacks share and that needs no OS, no board and no stack (layout.h): built and tested for every board, as Bazel's //link/drivers/bluetooth:layout.
tpp_link_driver(tpp_link_bluetooth_layout SOURCES layout.c)
if(TPP_BUILD_TESTS)
  tpp_link_host_test(bluetooth_layout_test test/layout_test.cc tpp_link_bluetooth_layout)
endif()

if(NOT TARGET tpp_link_board)
  return()
endif()

tpp_link_driver(tpp_link_bluetooth SOURCES connect.c hooks.c machine.c post.c DEPS tpp_link_conn tpp_link_handover tpp_link_board tpp_link_os)
tpp_link_driver(tpp_link_bluetooth_stub SOURCES stub.c DEPS tpp_link_bluetooth)
add_library(tpp::link_bluetooth ALIAS tpp_link_bluetooth)
add_library(tpp::link_bluetooth_stub ALIAS tpp_link_bluetooth_stub)

# The tests use googletest (fixtures, streamed messages); the stand-in lacks them, so without it only the libraries are built.
if(TPP_BUILD_TESTS AND GTest_FOUND)
  find_package(Threads REQUIRED)
  # The fake stack: a port (port.h) that a test drives as a central would, posting from a task of its own. A test links it instead of the stub.
  function(tpp_link_bluetooth_fake name)
    add_library(${name} STATIC test/fake.cc test/fake_port.cc test/fake_port_c.cc)
    target_include_directories(${name} PUBLIC "${TPP_REPO_ROOT}")
    target_compile_options(${name} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
    target_link_libraries(${name} PUBLIC ${ARGN} Threads::Threads PRIVATE tpp_link_warnings)
  endfunction()
  tpp_link_bluetooth_fake(tpp_link_bluetooth_fake tpp_link_bluetooth)

  # The tests of the binding over the fake stack. e2e_test runs two links in real time; the others are quick.
  foreach(name central close e2e factory machine queue report send wake write)
    tpp_link_host_test(bluetooth_${name}_test test/${name}_test.cc tpp_link_bluetooth_fake tpp_link_bluetooth tpp_link_conn tpp_link tpp_link_board tpp_link_os Threads::Threads)
  endforeach()
  tpp_link_host_test(bluetooth_cpp_test test/cpp_test.cc tpp_link_bluetooth_fake tpp_link_bluetooth tpp_link_conn tpp_link_cpp tpp_link tpp_link_board tpp_link_os Threads::Threads)
  tpp_link_host_test(bluetooth_stub_test test/stub_test.cc tpp_link_bluetooth_stub tpp_link_bluetooth tpp_link_conn tpp_link_cpp tpp_link tpp_link_board tpp_link_os)

  # The same binding built for a port that carries a unit of 100 at most, with its own copy of the fake.
  add_library(tpp_link_bluetooth_small STATIC connect.c hooks.c machine.c post.c)
  target_include_directories(tpp_link_bluetooth_small PUBLIC "${TPP_REPO_ROOT}")
  target_compile_definitions(tpp_link_bluetooth_small PUBLIC TPP_BT_PORT_MAX_UNIT=100u)
  target_link_libraries(tpp_link_bluetooth_small PUBLIC tpp_link_headers tpp_link_conn tpp_link_handover tpp_link_board tpp_link_os PRIVATE tpp_link_warnings)
  tpp_link_bluetooth_fake(tpp_link_bluetooth_small_fake tpp_link_bluetooth_small)
  tpp_link_host_test(bluetooth_limit_test test/limit_test.cc tpp_link_bluetooth_small_fake tpp_link_bluetooth_small tpp_link_conn tpp_link tpp_link_board tpp_link_os Threads::Threads)

  # The binding on the lock variant of the hand-over queue and of the flags of the sink (the CPUs without lock-free 32-bit atomics), with its own copy of the fake.
  add_library(tpp_link_bluetooth_locked STATIC connect.c hooks.c machine.c post.c)
  target_include_directories(tpp_link_bluetooth_locked PUBLIC "${TPP_REPO_ROOT}")
  target_link_libraries(tpp_link_bluetooth_locked PUBLIC tpp_link_headers tpp_link_conn tpp_link_handover_locked tpp_link_board tpp_link_os PRIVATE tpp_link_warnings)
  tpp_link_bluetooth_fake(tpp_link_bluetooth_locked_fake tpp_link_bluetooth_locked)
  foreach(name central close e2e factory machine queue report send wake write)
    tpp_link_host_test(bluetooth_locked_${name}_test test/${name}_test.cc tpp_link_bluetooth_locked_fake tpp_link_bluetooth_locked tpp_link_conn tpp_link tpp_link_board tpp_link_os Threads::Threads)
  endforeach()
endif()
