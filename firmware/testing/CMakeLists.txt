# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# What the tests of every firmware module share: on a computer, over the simulated chip (hw/sim) and Link's memory transport, with the test framework of link
# (googletest when it is installed, else the stand-in link/tests/minigtest). Added from firmware/CMakeLists.txt inside "if(TPP_BUILD_TESTS)"; each module's tests/
# folder then calls tpp_firmware_test. tpp_firmware_gtest is the framework, for a test that does not use the support (hw/arduino/tests).
add_library(tpp_firmware_gtest INTERFACE)
if(TARGET GTest::gtest_main)
  target_link_libraries(tpp_firmware_gtest INTERFACE GTest::gtest_main)
else()
  find_package(GTest QUIET)
  if(GTest_FOUND)
    target_link_libraries(tpp_firmware_gtest INTERFACE GTest::gtest_main)
  elseif(TARGET tpp_link_minigtest)
    target_link_libraries(tpp_firmware_gtest INTERFACE tpp_link_minigtest)
  else()
    add_library(tpp_firmware_minigtest STATIC "${TPP_REPO_ROOT}/link/tests/minigtest/gtest_main.cc")
    target_include_directories(tpp_firmware_minigtest PUBLIC "${TPP_REPO_ROOT}/link/tests/minigtest")
    target_link_libraries(tpp_firmware_gtest INTERFACE tpp_firmware_minigtest)
  endif()
endif()

# What the tests need of link: the posix OS port and the memory transport of the board "host" (a build for another board has no tests here).
if(NOT (TARGET tpp_link_os AND TARGET tpp_link_memory))
  message(STATUS "firmware tests: link has no OS port and no memory driver for this board, so no firmware test is built")
  return()
endif()
find_package(Threads REQUIRED)

# The support: the host of the tests, the rigs, and the Link code of fixture/ (lamp.proto).
add_library(tpp_firmware_test_support STATIC host.cpp)
target_include_directories(tpp_firmware_test_support PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/fixture")
target_compile_options(tpp_firmware_test_support PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(tpp_firmware_test_support PUBLIC tpp_firmware tpp_firmware_hw_sim tpp_link_memory tpp_link_cpp tpp_link tpp_firmware_gtest Threads::Threads
                      PRIVATE tpp_firmware_warnings)

# tpp_firmware_test(NAME [MORE SOURCES...]): the test program firmware_NAME from NAME.cpp of the calling folder, with the support.
function(tpp_firmware_test name)
  add_executable(firmware_${name} ${name}.cpp ${ARGN})
  target_link_libraries(firmware_${name} PRIVATE tpp_firmware_test_support tpp_firmware_warnings)
  target_compile_options(firmware_${name} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
  add_test(NAME firmware_${name} COMMAND firmware_${name})
endfunction()

# Every C++ header of the member compiles alone (check_headers.sh takes the C headers only: see checks.conf), with link's include root and the strict warnings.
set(tpp_fw_alone "")
foreach(tpp_root IN LISTS TPP_FW_MODULES ITEMS crypto .)
  file(GLOB_RECURSE tpp_fw_hpp RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/../${tpp_root}/include" "${CMAKE_CURRENT_SOURCE_DIR}/../${tpp_root}/include/*.hpp")
  foreach(h IN LISTS tpp_fw_hpp)
    string(MAKE_C_IDENTIFIER "${h}" id)
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/alone/${id}.cpp" CONTENT "#include \"${h}\"\n")
    list(APPEND tpp_fw_alone "${CMAKE_CURRENT_BINARY_DIR}/alone/${id}.cpp")
  endforeach()
endforeach()
add_library(tpp_firmware_headers_alone OBJECT ${tpp_fw_alone})
target_link_libraries(tpp_firmware_headers_alone PRIVATE tpp_firmware tpp_firmware_warnings)
target_compile_options(tpp_firmware_headers_alone PRIVATE -fno-exceptions -fno-rtti)
