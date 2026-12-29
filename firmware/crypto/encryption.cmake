# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Link's own protection in the build of a project, for ESP-IDF and for a computer. A project's CMakeLists.txt says
#   include("${TPP_RUNTIME_CPP}/firmware/crypto/encryption.cmake")
#   tpp_fw_encryption(<the folder gen> <the project folder>)
# before add_subdirectory(firmware) or, with ESP-IDF, between include(project.cmake) and project(). Whether encryption is on is not decided here: the generator writes
# <gen>/firmware/encryption.cmake when firmware.yaml has the block "encryption:", and no file when it has none.
# In a project with config/ the file is always there and follows config/encryption.ini. The key is in <project>/link-key.local ("fw key new"). It goes
# into one C file below the build folder, readable by its owner only, and from there into the image. It is never printed and never on a command line.

# Reads the key file and writes the C file with tpp_fw_link_key.
function(tpp_fw_link_key_source key_file out project)
  if(NOT EXISTS "${key_file}")
    message(FATAL_ERROR "Encryption is on, and there is no key: ${key_file} is missing. Make one with: fw key new --project ${project}")
  endif()
  set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${key_file}")
  file(READ "${key_file}" text)
  string(STRIP "${text}" text)
  string(LENGTH "${text}" length)
  if(NOT length EQUAL 64 OR NOT text MATCHES "^[0-9a-fA-F]+$")
    message(FATAL_ERROR "${key_file} is not a key: it must hold 64 hex digits and nothing else")
  endif()
  string(REGEX REPLACE "(..)" "0x\\1, " bytes "${text}")
  set(code "/* The key of this device, made by the build from link-key.local. A SECRET: never commit or send it, nor an image that holds it. */\n#include \"tpp/firmware/crypto/crypto.h\"\nconst uint8_t tpp_fw_link_key[TPP_LINK_KEY_BYTES] = {${bytes}};\n")
  set(old "")
  if(EXISTS "${out}")
    file(READ "${out}" old)
  endif()
  if(NOT old STREQUAL code)
    file(TOUCH "${out}")
    file(CHMOD "${out}" PERMISSIONS OWNER_READ OWNER_WRITE)
    file(WRITE "${out}" "${code}")
  endif()
endfunction()

# Forgets the settings of ESP-IDF in the build folder when encryption was switched since they were made: they come again from the sdkconfig defaults.
function(tpp_fw_settings_follow on)
  if(NOT SDKCONFIG OR NOT EXISTS "${SDKCONFIG}")
    return()
  endif()
  file(STRINGS "${SDKCONFIG}" was REGEX "^CONFIG_TPP_FW_ENCRYPTION=y")
  if((on AND was) OR (NOT on AND NOT was))
    return()
  endif()
  string(FIND "${SDKCONFIG}" "${CMAKE_BINARY_DIR}/" place)
  if(NOT place EQUAL 0)
    message(FATAL_ERROR "Encryption was switched, and ${SDKCONFIG} still has the settings from before. Delete that file, or set CONFIG_TPP_FW_ENCRYPTION in it.")
  endif()
  file(REMOVE "${SDKCONFIG}")
endfunction()

# Turns the protection on for the whole build when the generated files ask for it. A macro: it sets variables of the caller.
macro(tpp_fw_encryption tpp_gen tpp_project)
  set(TPP_FW_ENCRYPTION OFF)
  include("${tpp_gen}/firmware/encryption.cmake" OPTIONAL)
  if(COMMAND idf_build_set_property)
    tpp_fw_settings_follow(${TPP_FW_ENCRYPTION})
  endif()
  if(TPP_FW_ENCRYPTION)
    set(TPP_FW_LINK_KEY_C "${CMAKE_BINARY_DIR}/link_key.c")
    tpp_fw_link_key_source("${tpp_project}/link-key.local" "${TPP_FW_LINK_KEY_C}" "${tpp_project}")
    if(COMMAND idf_build_set_property)
      # Every component must see the same value, because it changes the size of Link's state. Link's component has no option for it.
      idf_build_set_property(COMPILE_DEFINITIONS "TPP_LINK_SECURITY=1" APPEND)
      idf_build_set_property(TPP_FW_LINK_KEY_C "${TPP_FW_LINK_KEY_C}")
      if(NOT SDKCONFIG_DEFAULTS AND EXISTS "${CMAKE_SOURCE_DIR}/sdkconfig.defaults")
        set(SDKCONFIG_DEFAULTS "${CMAKE_SOURCE_DIR}/sdkconfig.defaults")
      endif()
      list(APPEND SDKCONFIG_DEFAULTS "${TPP_RUNTIME_CPP}/firmware/boards/esp32s3/sdkconfig.encryption")
    else()
      set(TPP_LINK_SECURITY ON)
    endif()
  endif()
endmacro()
