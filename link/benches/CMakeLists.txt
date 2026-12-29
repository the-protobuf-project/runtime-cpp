# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The benchmark of the core on a clean pair (BUILD.bazel). Its main.cc includes link/benches/flags.h, which Bazel makes with
# the genrule flags_h: the flags the sources are built with, as text. Here it is written into the build tree at configure time.
set(tpp_bench_warnings "-Wall -Wextra -Wpedantic -Wconversion -Wshadow")
if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo" OR CMAKE_BUILD_TYPE STREQUAL "MinSizeRel")
  set(tpp_bench_mode "opt")
elseif(CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(tpp_bench_mode "dbg")
else()
  set(tpp_bench_mode "fastbuild")
endif()
set(tpp_bench_gen "${CMAKE_CURRENT_BINARY_DIR}/gen")
file(WRITE "${tpp_bench_gen}/link/benches/flags.h.tmp"
  "#define TPP_BENCH_CXXFLAGS \"-std=c++${TPP_CXX_STANDARD} -fno-exceptions -fno-rtti ${tpp_bench_warnings} -Werror\"\n"
  "#define TPP_BENCH_CFLAGS \"-std=c${TPP_C_STANDARD} ${tpp_bench_warnings} -Werror\"\n"
  "#define TPP_BENCH_MODE \"${tpp_bench_mode}\"\n")
configure_file("${tpp_bench_gen}/link/benches/flags.h.tmp" "${tpp_bench_gen}/link/benches/flags.h" COPYONLY)
add_library(tpp_link_bench STATIC bench.cc)
target_include_directories(tpp_link_bench PUBLIC "${TPP_REPO_ROOT}")
target_compile_options(tpp_link_bench PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(tpp_link_bench PUBLIC tpp_link_memory tpp_link_shared tpp_link PRIVATE tpp_link_warnings)
add_executable(bench main.cc)
target_include_directories(bench PRIVATE "${tpp_bench_gen}")
target_compile_options(bench PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(bench PRIVATE tpp_link_bench tpp_link_warnings)
if(TPP_BUILD_TESTS)
  tpp_link_host_test(bench_test bench_test.cc tpp_link_bench) # a small cell of each mode, as Bazel's //link/benches:bench_test
endif()
