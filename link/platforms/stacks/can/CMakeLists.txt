# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The CAN port (can.h) and the simulated bus (sim/) that stands in for a controller in the tests of the CAN driver. A port for a controller (TWAI, Zephyr CAN, SocketCAN) is
# source only and not built here: see link/platforms/ports.md. Added from link/platforms/CMakeLists.txt for every board: the port needs no OS and no board.
add_library(tpp_link_can_port INTERFACE) # the interface of the port: a header; a build adds the port of its stack
target_include_directories(tpp_link_can_port INTERFACE "${TPP_REPO_ROOT}")
target_link_libraries(tpp_link_can_port INTERFACE tpp_link_headers)

# The UDP port (udp/): the same port functions over two UDP sockets on 127.0.0.1, test only. Needs the sockets of the board (host), so it is added from the board's file.
# The simulated bus and the port functions over it: several nodes, arbitration, ACK, error states, loss, corruption, overrun, bus-off. Tests only.
if(TPP_BUILD_TESTS)
  add_library(tpp_link_can_sim STATIC sim/sim.c sim/sim_port.c sim/sim_run.c)
  target_link_libraries(tpp_link_can_sim PUBLIC tpp_link_can_port PRIVATE tpp_link_warnings)
endif()
