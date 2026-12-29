# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The application: main.cpp, the device from the folder above (the headers that the computer build runs), the generated headers and nanopb's files that ../CMakeLists.txt copied into
# the build directory, and the Wi-Fi bring-up of the UDP variant, which is the one of the C starter (../../../esp32s3/main/wifi.c). The component of the board is tpp_link.
get_filename_component(cpp_dir "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
get_filename_component(c_main "${CMAKE_CURRENT_LIST_DIR}/../../../esp32s3/main" ABSOLUTE)
set(srcs main.cpp "${CMAKE_BINARY_DIR}/starter_gen/acme/thermo/v1/thermo.pb.c" "${CMAKE_BINARY_DIR}/starter_gen/google/protobuf/duration.pb.c")   # nanopb's, in C
if(CONFIG_STARTER_TRANSPORT_UDP)
    list(APPEND srcs "${c_main}/wifi.c") # the Wi-Fi bring-up is the UDP variant's only
endif()
idf_component_register(SRCS ${srcs} INCLUDE_DIRS "." "${cpp_dir}" "${c_main}" "${CMAKE_BINARY_DIR}/starter_gen" REQUIRES tpp_link nanopb freertos esp_event esp_netif esp_wifi nvs_flash)
set_source_files_properties("${CMAKE_BINARY_DIR}/starter_gen/acme/thermo/v1/thermo.pb.c" "${CMAKE_BINARY_DIR}/starter_gen/google/protobuf/duration.pb.c" PROPERTIES COMPILE_OPTIONS "-std=c11")
# The warnings of the repository, as errors, on our files; no RTTI (ESP-IDF leaves it on by default), as the C++ layer is written for.
set_source_files_properties(main.cpp PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror;-fno-rtti")
if(CONFIG_STARTER_TRANSPORT_UDP)
    set_source_files_properties("${c_main}/wifi.c" PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror")
endif()
