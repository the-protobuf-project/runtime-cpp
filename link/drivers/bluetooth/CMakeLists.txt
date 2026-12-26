# The Bluetooth driver (peripheral role): the portable binding, a stub port, and with googletest the fake stack and the tests. Added from link/drivers/CMakeLists.txt.
# A stack's own port (NimBLE, BTstack, Zephyr) is a library with the functions of port.h that a device's program links instead of the stub. The binding needs the
# OS port and the board of the build, so a board without them builds none of this.
if(NOT TARGET tpp_link_board)
  return()
endif()

tpp_link_driver(tpp_link_bluetooth SOURCES connect.c hooks.c machine.c post.c DEPS tpp_link_conn tpp_link_handover tpp_link_board tpp_link_os)
tpp_link_driver(tpp_link_bluetooth_stub SOURCES stub.c DEPS tpp_link_bluetooth)
add_library(tpp::link_bluetooth ALIAS tpp_link_bluetooth)
add_library(tpp::link_bluetooth_stub ALIAS tpp_link_bluetooth_stub)
