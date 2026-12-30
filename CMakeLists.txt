# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.20)

# The root of the runtime: one folder per member, listed in tools/members.txt. A member is a CMake project of its own
# (cmake -S link); a new member needs its folder and one line there.
project(tpp_runtime_cpp VERSION 0.0.0 LANGUAGES C CXX)

option(TPP_BUILD_TESTS "Build and register the tests" ON)

# -Werror only when this is the top-level project, so a newer compiler in a user's project cannot break their build.
if(PROJECT_IS_TOP_LEVEL)
  set(tpp_werror_default ON)
else()
  set(tpp_werror_default OFF)
endif()
option(TPP_WERROR "Treat warnings as errors" ${tpp_werror_default})

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/tools/members.txt" tpp_member_lines)
set(tpp_members "")
foreach(line IN LISTS tpp_member_lines)
  string(REGEX REPLACE "#.*$" "" line "${line}")
  string(STRIP "${line}" line)
  if(NOT line STREQUAL "")
    list(APPEND tpp_members "${line}")
  endif()
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/members.txt")

if(TPP_BUILD_TESTS)
  enable_testing()
endif()

foreach(member IN LISTS tpp_members)
  add_subdirectory(${member})
endforeach()

if(TPP_BUILD_TESTS)
  # Checks of the whole repository (they need bash).
  add_test(NAME line_limit COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_line_limit.sh")
  add_test(NAME doc_comments COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_doc_comments.sh")
  add_test(NAME members COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_members.sh" "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME layers COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_layers.sh" "${CMAKE_CURRENT_SOURCE_DIR}") # rule 4: no include points up
  add_test(NAME layers_self_test COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_layers.sh" --self-test)
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND) # the READMEs and every snippet are current (tools/docgen), and docgen's own tests
    add_test(NAME docgen_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/docgen/docgen.py" --check --root "${CMAKE_CURRENT_SOURCE_DIR}")
    add_test(NAME docgen_test COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/docgen/docgen_test.py")
  endif()
  add_test(NAME folder_size COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_folder_size.sh" "${CMAKE_CURRENT_SOURCE_DIR}") # rule 3: a warning, never a failure
  # The API reference, with warnings as errors; without Doxygen the two tests are left out, with a note.
  add_test(NAME spdx COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_spdx.sh" "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME spdx_self_test COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_spdx.sh" --self-test)
  add_test(NAME source_docs COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_source_docs.sh" "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME source_docs_self_test COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_source_docs.sh" --self-test)
  # Every C and C++ file as clang-format writes it; skipped (77) without the clang-format of the pinned LLVM.
  add_test(NAME format COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_format.sh" "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME format_self_test COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_format.sh" --self-test)
  set_tests_properties(format format_self_test PROPERTIES SKIP_RETURN_CODE 77)
  # Cppcheck over firmware's modules, against its baseline (docs/coding-standard.md); skipped (77) without Cppcheck 2.
  add_test(NAME cppcheck_firmware COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_cppcheck.sh" firmware)
  add_test(NAME cppcheck_self_test COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_cppcheck.sh" --self-test)
  set_tests_properties(cppcheck_firmware cppcheck_self_test PROPERTIES SKIP_RETURN_CODE 77)
  find_program(TPP_DOXYGEN doxygen)
  if(TPP_DOXYGEN)
    add_test(NAME doxygen COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_doxygen.sh" "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/docs")
    add_test(NAME doxygen_self_test COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_doxygen.sh" --self-test "${CMAKE_CURRENT_SOURCE_DIR}")
  else()
    message(STATUS "No Doxygen: the tests doxygen and doxygen_self_test are left out")
  endif()
endif()
