# The platform layer (api.md section 7.1): the OS port and the board. Added from link/CMakeLists.txt before the drivers.
# The libraries are for a computer; the tests need nothing but what the stand-in of googletest offers.
function(tpp_link_platform name)
  cmake_parse_arguments(L "" "" "SOURCES;INCLUDES;DEFINES" ${ARGN})
  add_library(${name} STATIC ${L_SOURCES})
  target_include_directories(${name} PUBLIC "${TPP_REPO_ROOT}" ${L_INCLUDES})
  target_compile_definitions(${name} PRIVATE ${L_DEFINES})
  target_link_libraries(${name} PUBLIC tpp_link_headers PRIVATE tpp_link_warnings)
endfunction()

tpp_link_platform(tpp_link_os SOURCES os/posix/os.c)
tpp_link_platform(tpp_link_board SOURCES boards/host/board.c INCLUDES "${CMAKE_CURRENT_SOURCE_DIR}/boards/host")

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
  tpp_link_host_test(board_test boards/host/board_test.cc tpp_link_board)
  tpp_link_host_test(board_fail_test boards/host/board_fail_test.cc tpp_link_board_fail_missing tpp_link_board_fail_empty tpp_link_board_fail_zeros)
endif()
