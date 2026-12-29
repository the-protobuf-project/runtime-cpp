# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The application: the C++ program and the C twin, one of them by Kconfig, the start of NVS (storage.c, every configuration) and the Wi-Fi bring-up of the UDP and MQTT variants.
# The component of the board is tpp_link.
# The headers of the shared device (examples/thermometer/*.hpp) are found through the include path that tpp_link gives (the root of the repository).
set(tpp_main_srcs "storage.c")
if(CONFIG_LINK_EXAMPLE_TRANSPORT_UDP OR CONFIG_LINK_EXAMPLE_TRANSPORT_MQTT)
    list(APPEND tpp_main_srcs "wifi.c") # the Wi-Fi bring-up of the UDP and MQTT variants
endif()
if(CONFIG_LINK_EXAMPLE_C)
    list(APPEND tpp_main_srcs "main_c.c")
else()
    list(APPEND tpp_main_srcs "main.cpp")
endif()
idf_component_register(SRCS ${tpp_main_srcs} INCLUDE_DIRS "." REQUIRES tpp_link freertos esp_event esp_netif esp_timer esp_wifi nvs_flash)
# The warnings of the repository, as errors, on our files; no RTTI (ESP-IDF leaves it on by default), as the C++ layer is written for.
set_source_files_properties("main.cpp" PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror;-fno-rtti")
set_source_files_properties("main_c.c" "wifi.c" "storage.c" PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror")
