# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The service API of generator.md section 12 (C++): the headers that protoc-gen-link writes for the starter and Device (acme.table.hpp, Thermometer.service.hpp and Device.service.hpp,
# copies of the golden files of plugin/tests/cases/cpp_acme in link/plugin, which plugin/tests/cpp_service.rs proves equal), and the programs of 12.11 as tests.
# Added from link/tests/CMakeLists.txt. Needs the memory driver and calls; a build without calls has no test here.
if(TPP_LINK_CALLS)
  foreach(t members_test refusals_test service_test)
    add_executable(service_${t} ${t}.cc)
    target_include_directories(service_${t} PRIVATE "${TPP_REPO_ROOT}" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(service_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions -fno-rtti>)
    target_link_libraries(service_${t} PRIVATE tpp_link_cpp tpp_link_memory tpp_link ${tpp_gtest} tpp_link_warnings)
    add_test(NAME service_${t} COMMAND service_${t})
  endforeach()
endif()
