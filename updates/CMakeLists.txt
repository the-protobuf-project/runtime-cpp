cmake_minimum_required(VERSION 3.20)

# The updates member (firmware updates above Link), device side in C: a CMake project of its own (cmake -S updates) that the root CMakeLists.txt also adds.
# The standards come from tools/bazel/language.bzl, as in link/CMakeLists.txt. The public target is tpp::updates (the C core). The tests are Bazel's for now.
project(tpp_updates VERSION 0.0.0 LANGUAGES C)

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../tools/bazel/language.bzl" tpp_language)
string(REGEX MATCH "C_STD = \"c([0-9]+)\"" _ "${tpp_language}")
set(CMAKE_C_STANDARD "${CMAKE_MATCH_1}")
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

file(GLOB tpp_updates_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")
if(tpp_updates_sources)
  add_library(tpp_updates STATIC ${tpp_updates_sources})
  target_include_directories(tpp_updates PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include" PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  add_library(tpp::updates ALIAS tpp_updates)
endif()
