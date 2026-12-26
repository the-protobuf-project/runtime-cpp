# The host transports: memory (a pair in one process), udp, serial (a pty) and what they share (the pump). For tests and hosts,
# never for devices. Added from link/CMakeLists.txt. The libraries need only the public headers; the tests need googletest
# (the minigtest stand-in lacks some macros they use), so without it only the libraries are built.
function(tpp_link_driver name)
  cmake_parse_arguments(L "" "" "SOURCES;DEPS" ${ARGN})
  add_library(${name} STATIC ${L_SOURCES})
  target_include_directories(${name} PUBLIC "${TPP_REPO_ROOT}")
  target_link_libraries(${name} PUBLIC tpp_link_headers ${L_DEPS} PRIVATE tpp_link_warnings)
endfunction()

tpp_link_driver(tpp_link_memory SOURCES memory/pair.c memory/queue.c)
tpp_link_driver(tpp_link_udp SOURCES udp/udp.c)
tpp_link_driver(tpp_link_serial SOURCES serial/pty.c serial/pty_io.c)
tpp_link_driver(tpp_link_shared SOURCES shared/pump.c)
add_library(tpp::link_memory ALIAS tpp_link_memory)
add_library(tpp::link_udp ALIAS tpp_link_udp)
add_library(tpp::link_serial ALIAS tpp_link_serial)

if(TPP_BUILD_TESTS AND GTest_FOUND)
  # Tests: name, source, libraries. The pump test supplies fake core entry points, so it links no core.
  tpp_link_host_test(pair_test memory/pair_test.cc tpp_link_memory)
  tpp_link_host_test(udp_test udp/udp_test.cc tpp_link_udp)
  tpp_link_host_test(pty_test serial/pty_test.cc tpp_link_serial)
  tpp_link_host_test(pump_test shared/pump_test.cc tpp_link_shared tpp_link_memory)
elseif(TPP_BUILD_TESTS)
  message(STATUS "host tests: googletest not found, only the host libraries are built")
endif()
