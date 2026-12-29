# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The ESP-IDF flavour of the FreeRTOS OS port (api.md section 7.1), as a fragment for a component of a project: this directory is not
# a component itself, because its name would be that of IDF's own "freertos". In the CMakeLists.txt of a component of the project:
#   include(<repository>/link/platforms/os/freertos/idf.cmake)
#   idf_component_register(SRCS "main.c" ${TPP_OS_FREERTOS_SRCS} PRIV_INCLUDE_DIRS ${TPP_OS_FREERTOS_INCLUDE_DIRS} REQUIRES freertos esp_timer)
#   tpp_os_freertos_apply(${COMPONENT_LIB})
# The flavour is chosen by the macro TPP_OS_FREERTOS_IDF, which tpp_os_freertos_apply defines (flavour.h).
get_filename_component(_tpp_os_dir "${CMAKE_CURRENT_LIST_DIR}" ABSOLUTE)
set(TPP_OS_FREERTOS_SRCS "${_tpp_os_dir}/os.c")
# The root of the repository (for "link/platforms/os/os.h") and the public headers of the core (for "tpp/link/codes.h").
set(TPP_OS_FREERTOS_INCLUDE_DIRS "${_tpp_os_dir}/../../../.." "${_tpp_os_dir}/../../../include")

# Chooses the flavour and holds the file to the warnings of the repository (not -Wpedantic: the headers of ESP-IDF are not clean under it).
function(tpp_os_freertos_apply lib)
  target_compile_definitions(${lib} PRIVATE TPP_OS_FREERTOS_IDF)
  set_source_files_properties("${_tpp_os_dir}/os.c" PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror")
endfunction()
