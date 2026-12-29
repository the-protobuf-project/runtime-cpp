# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The board nrf52840dk for the Zephyr module (link/platforms/zephyr/CMakeLists.txt includes this file when CONFIG_TPP_LINK_BOARD_NRF52840DK is set; the
# variables are those of that file). Not a board.cmake: that name is the host's CMake protocol (link/platforms/CMakeLists.txt).
set(tpp_board "${tpp_platforms}/boards/nrf52840dk")
list(APPEND tpp_board_dirs "${tpp_board}")
list(APPEND tpp_zephyr_srcs "${tpp_board}/board.c") # the nonce and the UART table
# UDP has no sockets port on this board: its factories answer UNSUPPORTED (udp_stub.c), as Bluetooth's stub does for a build without a stack.
list(APPEND tpp_portable_srcs "${tpp_board}/udp_stub.c")

if(CONFIG_TPP_LINK_SERIAL)
  list(APPEND tpp_portable_srcs "${tpp_link_dir}/drivers/serial/pty.c" "${tpp_link_dir}/drivers/serial/pty_io.c" "${tpp_link_dir}/drivers/serial/connect.c")
  list(APPEND tpp_zephyr_srcs "${tpp_platforms}/stacks/uart/zephyr/zephyr.c" "${tpp_platforms}/stacks/uart/zephyr/io.c"
      "${tpp_platforms}/stacks/uart/zephyr/isr.c")
endif()

if(CONFIG_TPP_LINK_BLUETOOTH)
  if(NOT CONFIG_BT_GATT_DYNAMIC_DB)
    message(FATAL_ERROR "CONFIG_TPP_LINK_BLUETOOTH needs CONFIG_BT_GATT_DYNAMIC_DB=y (and CONFIG_BT_GATT_SERVICE_CHANGED=y)")
  endif()
  list(APPEND tpp_portable_srcs "${tpp_link_dir}/drivers/bluetooth/connect.c" "${tpp_link_dir}/drivers/bluetooth/hooks.c"
      "${tpp_link_dir}/drivers/bluetooth/machine.c" "${tpp_link_dir}/drivers/bluetooth/post.c" "${tpp_link_dir}/drivers/bluetooth/layout.c")
  file(GLOB tpp_zephyr_bt_srcs CONFIGURE_DEPENDS "${tpp_platforms}/stacks/bluetooth/zephyr/*.c")
  list(APPEND tpp_zephyr_srcs ${tpp_zephyr_bt_srcs})
  # The largest unit of the port: the local ATT MTU (the host's MIN(BT_L2CAP_RX_MTU, BT_L2CAP_TX_MTU), where the receive MTU is BT_BUF_ACL_RX_SIZE less the 4 bytes
  # of the L2CAP header) less the 3 bytes of a notification, at most 514 (port.h).
  set(tpp_mtu ${CONFIG_BT_L2CAP_TX_MTU})
  math(EXPR tpp_rx_mtu "${CONFIG_BT_BUF_ACL_RX_SIZE} - 4")
  if(tpp_rx_mtu LESS tpp_mtu)
    set(tpp_mtu ${tpp_rx_mtu})
  endif()
  math(EXPR tpp_unit "${tpp_mtu} - 3")
  if(tpp_unit LESS 20)
    message(FATAL_ERROR "CONFIG_BT_L2CAP_TX_MTU and CONFIG_BT_L2CAP_RX_MTU and CONFIG_BT_BUF_ACL_RX_SIZE (less 4) must be at least 23 for Link (see boards/nrf52840dk/bluetooth.conf)")
  elseif(tpp_unit GREATER 514)
    set(tpp_unit 514)
  endif()
  zephyr_compile_definitions(TPP_BT_PORT_MAX_UNIT=${tpp_unit}u)
else()
  list(APPEND tpp_portable_srcs "${tpp_link_dir}/drivers/bluetooth/stub.c") # Connect and Use answer UNSUPPORTED
endif()
