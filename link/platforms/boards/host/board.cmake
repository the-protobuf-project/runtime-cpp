# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The board "host" (a computer): the posix OS port, the board's nonce source and their tests. Included by link/platforms/CMakeLists.txt
# when TPP_LINK_BOARD is host; the paths are those of link/platforms, and tpp_link_platform is defined there. A new board writes its own file of this name.
tpp_link_platform(tpp_link_os SOURCES os/posix/os.c)
tpp_link_platform(tpp_link_board SOURCES boards/host/board.c INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}/boards/host")
# The stack ports of a computer (api.md section 7.1): its sockets, which the UDP driver reaches through the header that this define names, and its termios UARTs.
add_library(tpp_link_sockets INTERFACE)
target_compile_definitions(tpp_link_sockets INTERFACE "TPP_SOCKETS_H=\"link/platforms/stacks/sockets/posix.h\"")
# The CAN port over UDP datagrams on 127.0.0.1 (test only): a frame in each datagram, so that a C link and a Go link can share a session over CAN frames.
tpp_link_platform(tpp_link_can_udp SOURCES stacks/can/udp/codec.c stacks/can/udp/port.c stacks/can/udp/port_io.c)
target_link_libraries(tpp_link_can_udp PUBLIC tpp_link_can_port tpp_link_sockets tpp_link_os)
tpp_link_platform(tpp_link_uart SOURCES stacks/uart/termios/termios.c stacks/uart/termios/wait.c stacks/uart/termios/pty.c)
target_link_libraries(tpp_link_uart PUBLIC tpp_link_os)

if(TPP_BUILD_TESTS)
  find_package(Threads REQUIRED)
  # board.c again with another source in place of /dev/urandom and its function under another name: a source that fails.
  foreach(case missing empty zeros)
    if(case STREQUAL "missing")
      set(path "/nonexistent/urandom")
    elseif(case STREQUAL "empty")
      set(path "/dev/null")
    else()
      set(path "/dev/zero")
    endif()
    tpp_link_platform(tpp_link_board_fail_${case} SOURCES boards/host/board.c INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}/boards/host"
      DEFINES "TPP_BOARD_HOST_RANDOM=\"${path}\"" tpp_board_nonce=tpp_board_nonce_${case}
              tpp_board_uarts=tpp_board_uarts_${case} tpp_board_uart_count=tpp_board_uart_count_${case})
  endforeach()
  tpp_link_host_test(os_test os/posix/os_test.cc tpp_link_os Threads::Threads)
  tpp_link_host_test(uart_test stacks/uart/termios/uart_test.cc tpp_link_uart Threads::Threads)
  # The widening of the tick count of plain FreeRTOS over a fake tick source (os/freertos/ticks.h): it needs no kernel and no OS port.
  tpp_link_platform(tpp_link_ticks_probe SOURCES os/freertos/ticks_probe.c)
  tpp_link_host_test(ticks_test os/freertos/ticks_test.cc tpp_link_ticks_probe)
  tpp_link_host_test(board_test boards/host/board_test.cc tpp_link_board)
  tpp_link_host_test(board_fail_test boards/host/board_fail_test.cc tpp_link_board_fail_missing tpp_link_board_fail_empty tpp_link_board_fail_zeros)
endif()
