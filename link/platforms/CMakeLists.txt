# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The platform layer (api.md section 7.1): the OS port and the board of the build, chosen by -DTPP_LINK_BOARD=<board> (default host).
# boards/<board>/board.cmake names the OS port and the sources, as a function call each, and registers the tests of the board. With a value that has
# no such file only what needs no OS is built: no tpp_link_os and no tpp_link_board target, so the drivers udp, serial and memory (and what uses them) are left out.
# Added from link/CMakeLists.txt before the drivers.
function(tpp_link_platform name)
  cmake_parse_arguments(L "" "" "SOURCES;INCLUDES;DEFINES" ${ARGN})
  add_library(${name} STATIC ${L_SOURCES})
  target_include_directories(${name} PUBLIC "${TPP_REPO_ROOT}" ${L_INCLUDES})
  target_compile_definitions(${name} PRIVATE ${L_DEFINES})
  target_link_libraries(${name} PUBLIC tpp_link_headers PRIVATE tpp_link_warnings)
endfunction()

add_subdirectory(stacks/can) # the CAN port and its simulated bus: no OS, no board

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/boards/${TPP_LINK_BOARD}/board.cmake")
  include("${CMAKE_CURRENT_SOURCE_DIR}/boards/${TPP_LINK_BOARD}/board.cmake")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/boards/${TPP_LINK_BOARD}/board.cmake")
  # The stack ports that a computer can build and test: the pure parts of the NimBLE and BTstack ports (their CMakeLists.txt return for any board but host).
  add_subdirectory(stacks/bluetooth/nimble)
  add_subdirectory(stacks/bluetooth/btstack)
else()
  message(STATUS "board ${TPP_LINK_BOARD}: no boards/${TPP_LINK_BOARD}/board.cmake, so only what needs no OS is built")
endif()
add_subdirectory(stacks/mqtt) # the MQTT client port and the minimal client (after the board, whose sockets port the client needs; the port and the codec need no OS)
