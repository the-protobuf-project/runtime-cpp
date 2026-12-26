# Host-side transports (pair, udp, pty), the bad link and the pump: for tests and hosts, never for devices.
# Included from the top CMakeLists.txt. The libraries need only the public headers; the tests need googletest
# (the minigtest stand-in lacks some macros they use), so without it only the libraries are built.
function(tpp_host_lib name)
  cmake_parse_arguments(L "" "" "SOURCES;DEPS" ${ARGN})
  add_library(${name} STATIC ${L_SOURCES})
  target_include_directories(${name} PUBLIC "${PROJECT_SOURCE_DIR}")
  target_link_libraries(${name} PUBLIC tpp_link_headers ${L_DEPS} PRIVATE tpp_warnings)
endfunction()

tpp_host_lib(tpp_host_pair SOURCES pair/pair.c pair/queue.c)
tpp_host_lib(tpp_host_udp SOURCES udp/udp.c)
tpp_host_lib(tpp_host_pty SOURCES pty/pty.c pty/pty_io.c)
tpp_host_lib(tpp_host_badlink SOURCES badlink/badlink.c badlink/fate.c badlink/rng.c badlink/store.c)
tpp_host_lib(tpp_host_pump SOURCES pump/pump.c)

# The soak: two links over a seeded bad link in virtual time (soak/BUILD.bazel). C++ without exceptions and RTTI, as in CXX_OPTS.
# repro_cancel.cc is a reproduction of a finding and is built by Bazel only.
add_library(tpp_host_soak STATIC soak/ledger.cc soak/node.cc soak/node_send.cc soak/sim.cc)
target_include_directories(tpp_host_soak PUBLIC "${PROJECT_SOURCE_DIR}")
target_compile_options(tpp_host_soak PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(tpp_host_soak PUBLIC tpp_host_badlink tpp_host_pair tpp_host_pump tpp_link PRIVATE tpp_warnings)
add_executable(soak soak/main.cc)
target_compile_options(soak PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(soak PRIVATE tpp_host_soak tpp_warnings)

# The benchmark of the core on a clean pair (bench/BUILD.bazel). Its main.cc includes host/bench/flags.h, which Bazel makes with
# the genrule flags_h: the flags the sources are built with, as text. Here it is written into the build tree at configure time.
set(tpp_bench_warnings "-Wall -Wextra -Wpedantic -Wconversion -Wshadow")
if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
  set(tpp_bench_mode "opt")
elseif(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(tpp_bench_mode "dbg")
else()
  set(tpp_bench_mode "fastbuild")
endif()
set(tpp_bench_gen "${CMAKE_CURRENT_BINARY_DIR}/bench_gen")
file(WRITE "${tpp_bench_gen}/host/bench/flags.h.tmp"
  "#define TPP_BENCH_CXXFLAGS \"-std=c++${TPP_CXX_STANDARD} -fno-exceptions -fno-rtti ${tpp_bench_warnings} -Werror\"\n"
  "#define TPP_BENCH_CFLAGS \"-std=c${TPP_C_STANDARD} ${tpp_bench_warnings} -Werror\"\n"
  "#define TPP_BENCH_MODE \"${tpp_bench_mode}\"\n")
configure_file("${tpp_bench_gen}/host/bench/flags.h.tmp" "${tpp_bench_gen}/host/bench/flags.h" COPYONLY)
add_library(tpp_host_bench STATIC bench/bench.cc)
target_include_directories(tpp_host_bench PUBLIC "${PROJECT_SOURCE_DIR}")
target_compile_options(tpp_host_bench PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(tpp_host_bench PUBLIC tpp_host_pair tpp_host_pump tpp_link PRIVATE tpp_warnings)
add_executable(bench bench/main.cc)
target_include_directories(bench PRIVATE "${tpp_bench_gen}")
target_compile_options(bench PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(bench PRIVATE tpp_host_bench tpp_warnings)

if(TPP_BUILD_TESTS AND GTest_FOUND)
  # Tests: name, source, libraries. The pump test supplies fake core entry points, so it links no core.
  function(tpp_host_test name src)
    add_executable(host_${name} ${src})
    target_include_directories(host_${name} PRIVATE "${PROJECT_SOURCE_DIR}")
    target_compile_options(host_${name} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
    target_link_libraries(host_${name} PRIVATE ${ARGN} ${tpp_gtest} tpp_warnings)
    add_test(NAME host_${name} COMMAND host_${name})
  endfunction()

  tpp_host_test(pair_test pair/pair_test.cc tpp_host_pair)
  tpp_host_test(udp_test udp/udp_test.cc tpp_host_udp)
  tpp_host_test(pty_test pty/pty_test.cc tpp_host_pty)
  tpp_host_test(badlink_basic_test badlink/badlink_basic_test.cc tpp_host_badlink)
  tpp_host_test(badlink_rates_test badlink/badlink_rates_test.cc tpp_host_badlink)
  tpp_host_test(badlink_receive_test badlink/badlink_receive_test.cc tpp_host_badlink)
  tpp_host_test(pump_test pump/pump_test.cc tpp_host_pump tpp_host_pair)
elseif(TPP_BUILD_TESTS)
  message(STATUS "host tests: googletest not found, only the host libraries are built")
endif()
