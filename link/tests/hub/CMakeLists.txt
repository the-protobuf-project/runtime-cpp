# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Tests of the hub (tpp/link_hub.h, generator.md section 12.13 of the link repository). Added from link/tests/CMakeLists.txt. The wire test needs the memory driver,
# so it is built only when a board with drivers is (the caller adds this directory inside that case).
foreach(t attach_test events_test fill_test route_test wire_test)
  add_executable(hub_${t} ${t}.cc)
  target_include_directories(hub_${t} PRIVATE "${TPP_REPO_ROOT}")
  target_compile_options(hub_${t} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
  target_link_libraries(hub_${t} PRIVATE tpp_link_hub tpp_link_memory tpp_link ${tpp_gtest} tpp_link_warnings)
  add_test(NAME hub_${t} COMMAND hub_${t})
endforeach()
