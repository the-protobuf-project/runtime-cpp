cmake_minimum_required(VERSION 3.20)

# The language standards live in bazel/language.bzl, the one place to change
# them. Read C_STD = "c11" and CXX_STD = "c++20" from there.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/bazel/language.bzl" tpp_language)
string(REGEX MATCH "C_STD = \"c([0-9]+)\"" _ "${tpp_language}")
set(TPP_C_STANDARD "${CMAKE_MATCH_1}")
string(REGEX MATCH "CXX_STD = \"c\\+\\+([0-9]+)\"" _ "${tpp_language}")
set(TPP_CXX_STANDARD "${CMAKE_MATCH_1}")
if(NOT TPP_C_STANDARD OR NOT TPP_CXX_STANDARD)
  message(FATAL_ERROR "cannot read C_STD and CXX_STD from bazel/language.bzl")
endif()

project(tpp_runtime_cpp VERSION 0.0.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD "${TPP_C_STANDARD}")
set(CMAKE_CXX_STANDARD "${TPP_CXX_STANDARD}")
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_EXTENSIONS OFF)

option(TPP_BUILD_TESTS "Build and register the tests" ON)

# -Werror only when this is the top-level project, so a newer compiler in a
# user's project cannot break their build.
if(PROJECT_IS_TOP_LEVEL)
  set(tpp_werror_default ON)
else()
  set(tpp_werror_default OFF)
endif()
option(TPP_WERROR "Treat warnings as errors" ${tpp_werror_default})

# The warning set of bazel/language.bzl.
add_library(tpp_warnings INTERFACE)
target_compile_options(tpp_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
if(TPP_WERROR)
  target_compile_options(tpp_warnings INTERFACE -Werror)
endif()

# The C core: no allocation, no operating system calls.
add_library(tpp_placeholder_core STATIC placeholder/placeholder.c)
target_include_directories(tpp_placeholder_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(tpp_placeholder_core PRIVATE tpp_warnings)

# The header-only C++ API over the C ABI.
add_library(tpp_placeholder_cpp INTERFACE)
target_include_directories(tpp_placeholder_cpp INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(tpp_placeholder_cpp INTERFACE tpp_placeholder_core)
target_compile_options(tpp_placeholder_cpp INTERFACE
  $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>
  $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>)

if(TPP_BUILD_TESTS)
  enable_testing()
  add_executable(placeholder_smoke_test placeholder/placeholder_smoke_test.cc)
  target_link_libraries(placeholder_smoke_test PRIVATE tpp_placeholder_cpp tpp_warnings)
  add_test(NAME placeholder_smoke_test COMMAND placeholder_smoke_test)
endif()
