# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The nanopb adapter (docs/generator.md section 13.3 of the link repository): tpp_link_codec and CodecFor<T> over pb_encode and pb_decode. Optional and outside the core: link/CMakeLists.txt
# adds this folder, and it builds only when TPP_NANOPB_DIR names a nanopb folder (zlib licence, https://github.com/nanopb/nanopb, 0.4.9.3 tested). Nothing is downloaded or copied.
#   cmake -S link -B build -DTPP_NANOPB_DIR=/path/to/nanopb          (or the environment variable TPP_NANOPB_DIR)
# Targets: tpp_nanopb (the three C files of nanopb) and tpp::link_nanopb (the two headers, nanopb.h and nanopb.hpp; it links tpp_nanopb). The same file serves a project that is not
# ours: add_subdirectory(<repository>/link/adapters/nanopb) in a Pico SDK project; in a Zephyr application after find_package(Zephyr) (it makes the Zephyr library tpp_link_nanopb); as a
# component directory of ESP-IDF (list(APPEND EXTRA_COMPONENT_DIRS <repository>/link/adapters/nanopb), the component is named nanopb). README.md has the lines.
if(NOT TPP_NANOPB_DIR AND DEFINED ENV{TPP_NANOPB_DIR})
  set(TPP_NANOPB_DIR "$ENV{TPP_NANOPB_DIR}")
endif()
set(TPP_NANOPB_DIR "${TPP_NANOPB_DIR}" CACHE PATH "The nanopb folder (pb.h, pb_common.c, pb_encode.c, pb_decode.c): needed by the adapter, never downloaded")
if(NOT TPP_NANOPB_DIR)
  message(STATUS "nanopb adapter: SKIPPED, no nanopb folder was given. It needs nanopb (zlib licence, https://github.com/nanopb/nanopb, 0.4.9.3 tested) and never downloads it: -DTPP_NANOPB_DIR=/path/to/nanopb")
  return()
endif()
set(tpp_nanopb_files pb_common.c pb_encode.c pb_decode.c)
foreach(f pb.h pb_common.h pb_encode.h pb_decode.h ${tpp_nanopb_files})
  if(NOT EXISTS "${TPP_NANOPB_DIR}/${f}")
    message(FATAL_ERROR "TPP_NANOPB_DIR=${TPP_NANOPB_DIR} has no ${f}: it must be the folder of a nanopb 0.4 checkout")
  endif()
endforeach()
set(tpp_nanopb_sources)
foreach(f ${tpp_nanopb_files})
  list(APPEND tpp_nanopb_sources "${TPP_NANOPB_DIR}/${f}")
endforeach()
get_filename_component(tpp_nanopb_include "${CMAKE_CURRENT_LIST_DIR}/include" ABSOLUTE)
get_filename_component(tpp_link_include "${CMAKE_CURRENT_LIST_DIR}/../../include" ABSOLUTE) # tpp/link_typed.h and tpp/link/cpp/codec.hpp: no core library is needed

if(ESP_PLATFORM)
  idf_component_register(SRCS ${tpp_nanopb_sources} INCLUDE_DIRS "${tpp_nanopb_include}" "${TPP_NANOPB_DIR}" "${tpp_link_include}")
  return()
elseif(DEFINED ZEPHYR_BASE)
  zephyr_library_named(tpp_link_nanopb)
  zephyr_library_sources(${tpp_nanopb_sources})
  zephyr_include_directories("${tpp_nanopb_include}" "${TPP_NANOPB_DIR}" "${tpp_link_include}")
  return()
endif()

add_library(tpp_nanopb STATIC ${tpp_nanopb_sources})
target_include_directories(tpp_nanopb SYSTEM PUBLIC "${TPP_NANOPB_DIR}")
add_library(tpp_link_nanopb INTERFACE)
target_include_directories(tpp_link_nanopb INTERFACE "${tpp_nanopb_include}" "${tpp_link_include}")
target_link_libraries(tpp_link_nanopb INTERFACE tpp_nanopb)
add_library(tpp::link_nanopb ALIAS tpp_link_nanopb)

if(TPP_BUILD_TESTS AND TARGET tpp_link_warnings)
  # The copies of nanopb's generated files, under the names that their #include lines give (as the genrules of BUILD.bazel do).
  set(tpp_gen "${CMAKE_CURRENT_BINARY_DIR}")
  set(tpp_copies test/adapter_test.pb.h:gen/adapter_test.pb.h test/adapter_test.pb.c:gen/adapter_test.pb.c bare/adapter_test.pb.h:gen_bare/adapter_test.pb.h
      small/adapter_test.pb.h:gen_small/adapter_test.pb.h starter/acme/thermo/v1/thermo.pb.h:gen/acme/thermo/v1/thermo.pb.h
      starter/acme/thermo/v1/thermo.pb.c:gen/acme/thermo/v1/thermo.pb.c starter/google/protobuf/duration.pb.h:gen/google/protobuf/duration.pb.h
      starter/google/protobuf/duration.pb.c:gen/google/protobuf/duration.pb.c)
  foreach(pair IN LISTS tpp_copies)
    string(REPLACE ":" ";" pair "${pair}")
    list(GET pair 0 from)
    list(GET pair 1 to)
    configure_file("${CMAKE_CURRENT_LIST_DIR}/tests/golden/${from}.golden" "${tpp_gen}/${to}" COPYONLY) # re-runs CMake when a copy changes
  endforeach()
  add_library(tpp_nanopb_payloads STATIC "${tpp_gen}/gen/adapter_test.pb.c" "${tpp_gen}/gen/acme/thermo/v1/thermo.pb.c" "${tpp_gen}/gen/google/protobuf/duration.pb.c")
  target_include_directories(tpp_nanopb_payloads PUBLIC "${tpp_gen}/gen")
  target_link_libraries(tpp_nanopb_payloads PUBLIC tpp_nanopb)

  add_executable(nanopb_c_test tests/c_test.c)
  target_link_libraries(nanopb_c_test PRIVATE tpp::link_nanopb tpp_nanopb_payloads tpp_link_warnings)
  add_test(NAME nanopb_c_test COMMAND nanopb_c_test)
  add_executable(nanopb_cpp_test tests/cpp_test.cc)
  target_compile_options(nanopb_cpp_test PRIVATE -fno-exceptions)
  target_link_libraries(nanopb_cpp_test PRIVATE tpp::link_nanopb tpp_nanopb_payloads ${tpp_gtest} tpp_link_warnings)
  add_test(NAME nanopb_cpp_test COMMAND nanopb_cpp_test)
  add_library(tpp_nanopb_starter_codecs STATIC tests/starter_codecs.c tests/starter_codecs.cc)
  target_link_libraries(tpp_nanopb_starter_codecs PUBLIC tpp::link_nanopb tpp_nanopb_payloads)
  # The compile-time check fires (a negative test), and the library allocates nothing.
  set(tpp_nb "${CMAKE_CURRENT_LIST_DIR}/tests")
  add_test(NAME nanopb_negative_test COMMAND bash "${tpp_nb}/negative_test.sh" "${TPP_NANOPB_DIR}/pb.h" "${tpp_nanopb_include}/tpp/link/nanopb.h"
           "${tpp_link_include}/tpp/link.h" "${tpp_link_include}/tpp/link/cpp/codec.hpp" "${tpp_gen}/gen_bare/adapter_test.pb.h"
           "${tpp_gen}/gen_small/adapter_test.pb.h" "${tpp_gen}/gen/adapter_test.pb.h")
  set_tests_properties(nanopb_negative_test PROPERTIES ENVIRONMENT "CC=${CMAKE_C_COMPILER};CXX=${CMAKE_CXX_COMPILER}")
  add_test(NAME nanopb_no_alloc COMMAND bash "${tpp_nb}/no_alloc_test.sh" "$<TARGET_FILE:tpp_nanopb>")
endif()
