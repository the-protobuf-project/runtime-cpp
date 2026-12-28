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

# The service glue and the host over Link (include/tpp/updates/service.h, host.h): they need the generated files of golden/ and nanopb (never downloaded: -DTPP_NANOPB_DIR=<folder>), and
# a Link built with streaming. Off by default. Targets: tpp::updates_service (the device glue) and tpp::updates_host (the host in C). The two roles of the generated service write the same
# names, so the host's copy is built with two renamed (as the Bazel target does) and each role has an include folder of its own for tpp/updates/v1/updates.service.h.
option(TPP_UPDATES_SERVICE "Build the service glue and the host over Link (needs nanopb and a Link with streaming)" OFF)
if(TPP_UPDATES_SERVICE AND TARGET tpp_link_nanopb AND TARGET tpp_link_hub)
  set(tpp_gold "${CMAKE_CURRENT_SOURCE_DIR}/golden")
  set(tpp_gen "${CMAKE_CURRENT_BINARY_DIR}/gen")
  file(GLOB_RECURSE tpp_golden_files RELATIVE "${tpp_gold}" CONFIGURE_DEPENDS "${tpp_gold}/*.golden")
  foreach(f IN LISTS tpp_golden_files)
    string(REGEX REPLACE "\\.golden$" "" copy "${f}")
    string(REGEX REPLACE "^updates_" "" copy "${copy}") # updates_device/x.c becomes device/x.c; nanopb/ and host/ likewise
    configure_file("${tpp_gold}/${f}" "${tpp_gen}/${copy}" COPYONLY)
  endforeach()
  file(GLOB tpp_pb_sources "${tpp_gen}/nanopb/tpp/updates/v1/*.pb.c" "${tpp_gen}/nanopb/google/protobuf/*.pb.c")
  add_library(tpp_updates_payloads STATIC ${tpp_pb_sources})
  target_include_directories(tpp_updates_payloads PUBLIC "${tpp_gen}/nanopb")
  target_link_libraries(tpp_updates_payloads PUBLIC tpp_link_nanopb)
  add_library(tpp_updates_table STATIC "${tpp_gen}/device/link.table.c")
  target_include_directories(tpp_updates_table PUBLIC "${tpp_gen}/device")
  target_link_libraries(tpp_updates_table PUBLIC tpp_link_typed)
  foreach(role device host)
    add_library(tpp_updates_${role}_generated STATIC "${tpp_gen}/${role}/tpp/updates/v1/updates.service.c")
    target_include_directories(tpp_updates_${role}_generated PUBLIC "${tpp_gen}/${role}" "${CMAKE_CURRENT_SOURCE_DIR}/golden")
    target_link_libraries(tpp_updates_${role}_generated PUBLIC tpp_updates_payloads tpp_updates_table tpp_link_hub)
  endforeach()
  target_compile_definitions(tpp_updates_host_generated PUBLIC updates_link_attach=updates_host_link_attach updates_link_use=updates_host_link_use)
  file(GLOB tpp_service_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/service/*.c")
  file(GLOB tpp_host_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/host/*.c")
  list(FILTER tpp_service_sources EXCLUDE REGEX "_test\\.c$")
  list(FILTER tpp_host_sources EXCLUDE REGEX "_test\\.c$")
  add_library(tpp_updates_service STATIC ${tpp_service_sources})
  target_link_libraries(tpp_updates_service PUBLIC tpp_updates tpp_updates_device_generated)
  add_library(tpp_updates_host STATIC ${tpp_host_sources})
  target_link_libraries(tpp_updates_host PUBLIC tpp_updates tpp_updates_host_generated)
  add_library(tpp::updates_service ALIAS tpp_updates_service)
  add_library(tpp::updates_host ALIAS tpp_updates_host)
elseif(TPP_UPDATES_SERVICE)
  message(STATUS "updates service and host: SKIPPED, needs the Link targets tpp_link_hub and tpp_link_nanopb (a nanopb folder, -DTPP_NANOPB_DIR, and Link added before this folder)")
endif()

# The build check of a product's key table (adaptors/check_keys.sh): tpp_updates_check_keys(<target> <key table file>...) makes the target fail to build when a file holds a test key id.
function(tpp_updates_check_keys target)
  add_custom_target(${target}_keys ALL COMMAND sh "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/adaptors/check_keys.sh" ${ARGN} COMMENT "key table check for ${target}" VERBATIM)
  add_dependencies(${target} ${target}_keys)
endfunction()
