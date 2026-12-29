# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the Link member: the API tests, one directory per area, the bad link, the soak, the vectors. Added from
# link/CMakeLists.txt inside "if(TPP_BUILD_TESTS)": tpp_link_warnings, tpp_link, ${tpp_gtest} and TPP_LINK_VECTORS_DIR are defined there.
foreach(t abi_test config_test stream_config_test validation_test lifecycle_test entry_test layout_test mtu_range_test now_ms_test)
  add_executable(${t} api/${t}.cc)
  target_include_directories(${t} PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(${t} PRIVATE tpp_link tpp_link_typed ${tpp_gtest} tpp_link_warnings)
  add_test(NAME ${t} COMMAND ${t})
endforeach()

# The tpp_link dependency: every vector file opens and is not empty.
file(GLOB tpp_vector_files "${TPP_LINK_VECTORS_DIR}/*.linkvec")
if(tpp_vector_files)
  add_executable(link_vectors_test api/link_vectors_test.cc)
  target_link_libraries(link_vectors_test PRIVATE tpp_link_warnings)
  add_test(NAME link_vectors_test COMMAND link_vectors_test ${tpp_vector_files})
else()
  message(WARNING "no *.linkvec files in ${TPP_LINK_VECTORS_DIR}: link_vectors_test is not built")
endif()

add_subdirectory(calls)
add_subdirectory(channel)
add_subdirectory(cpp)
add_subdirectory(factories)
add_subdirectory(frame)
add_subdirectory(hub)
add_subdirectory(messages)
add_subdirectory(packet)
add_subdirectory(service)
add_subdirectory(services_cross) # Bazel only: the C device of the mixed-language test (the host is a Kotlin jar)
add_subdirectory(session)
add_subdirectory(setup)
add_subdirectory(trace)
add_subdirectory(vectors)

# The bad link (a seeded lossy link for tests) and its tests.
add_library(tpp_link_badlink STATIC badlink/badlink.c badlink/fate.c badlink/rng.c badlink/store.c)
target_include_directories(tpp_link_badlink PUBLIC "${TPP_REPO_ROOT}")
target_link_libraries(tpp_link_badlink PUBLIC tpp_link_headers PRIVATE tpp_link_warnings)

# The soak: two links over a seeded bad link in virtual time (soak/BUILD.bazel). C++ without exceptions and RTTI, as in CXX_OPTS.
# repro_cancel.cc is a reproduction of a finding and is built by Bazel only.
add_library(tpp_link_soak STATIC soak/ledger.cc soak/node.cc soak/node_send.cc soak/sim.cc)
target_include_directories(tpp_link_soak PUBLIC "${TPP_REPO_ROOT}")
target_compile_options(tpp_link_soak PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(tpp_link_soak PUBLIC tpp_link_badlink tpp_link_memory tpp_link_shared tpp_link PRIVATE tpp_link_warnings)
add_executable(soak soak/main.cc)
target_compile_options(soak PRIVATE -fno-exceptions -fno-rtti)
target_link_libraries(soak PRIVATE tpp_link_soak tpp_link_warnings)

if(GTest_FOUND)
  tpp_link_host_test(soak_test soak/soak_test.cc tpp_link_soak) # 3 seeds of the mild profile, as Bazel's //link/tests/soak:soak_test
  tpp_link_host_test(badlink_basic_test badlink/badlink_basic_test.cc tpp_link_badlink)
  tpp_link_host_test(badlink_rates_test badlink/badlink_rates_test.cc tpp_link_badlink)
  tpp_link_host_test(badlink_receive_test badlink/badlink_receive_test.cc tpp_link_badlink)
endif()

# Streaming calls over the bad link (badlink/BUILD.bazel: badlink_stream_test); C++20 without exceptions and RTTI.
if(TPP_LINK_STREAMING)
  add_executable(badlink_stream_test badlink/badlink_stream_test.cc)
  target_include_directories(badlink_stream_test PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(badlink_stream_test PRIVATE -fno-exceptions -fno-rtti)
  target_link_libraries(badlink_stream_test PRIVATE tpp_link_badlink tpp_link_cpp tpp_link_memory tpp_link_conn tpp_link ${tpp_gtest} tpp_link_warnings)
  add_test(NAME badlink_stream_test COMMAND badlink_stream_test)
endif()
