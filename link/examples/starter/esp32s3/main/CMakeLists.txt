# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The application: main.c, the device from the folder above (the sources that the computer build runs), the generated files and nanopb's that ../CMakeLists.txt copied
# into the build directory, and the Wi-Fi bring-up of the UDP variant. The component of the board is tpp_link.
get_filename_component(starter "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(gen "${CMAKE_BINARY_DIR}/starter_gen")
set(portable "${starter}/device.c" "${starter}/device_replay.c" "${starter}/ramp.c" "${gen}/acme/thermo/v1/thermo.service.c" "${gen}/link.table.c")
set(nanopb_files "${gen}/acme/thermo/v1/thermo.pb.c" "${gen}/google/protobuf/duration.pb.c")   # written by nanopb's generator: no warning flags of ours
set(srcs main.c "${starter}/report.c" ${portable} ${nanopb_files})
if(CONFIG_STARTER_TRANSPORT_UDP)
    list(APPEND srcs "wifi.c") # the Wi-Fi bring-up is the UDP variant's only
endif()
idf_component_register(SRCS ${srcs} INCLUDE_DIRS "." "${starter}" "${gen}" REQUIRES tpp_link nanopb freertos esp_event esp_netif esp_wifi nvs_flash)
set_source_files_properties(${nanopb_files} PROPERTIES COMPILE_OPTIONS "-std=c11")
# The warnings of the repository, as errors, on our files. The portable ones (they include no ESP-IDF header but the C library's) are also C11 and -Wpedantic; report.c prints,
# and the stdio.h of ESP-IDF is not clean under -Wpedantic.
set_source_files_properties(main.c wifi.c "${starter}/report.c" PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror")
set_source_files_properties(${portable} PROPERTIES COMPILE_OPTIONS "-std=c11;-Wall;-Wextra;-Wpedantic;-Wconversion;-Wshadow;-Werror")
