# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The cryptography of Link's protection for a computer: src/psa.c, the file that the ESP32-S3 uses too, over Mbed TLS 4 built from sources that are already here. Added by
# ../CMakeLists.txt when TPP_LINK_SECURITY is ON. Nothing is downloaded. (Link's own tests use another library, Mbed TLS 3.6: TPP_MBEDTLS_DIR.)
set(TPP_MBEDTLS4_DIR "" CACHE PATH "The folder of Mbed TLS 4 that holds tf-psa-crypto; empty: the one inside ESP-IDF, from the environment variable TPP_IDF_PATH or IDF_PATH")
set(tpp_psa "")
foreach(tpp_dir "${TPP_MBEDTLS4_DIR}" "$ENV{TPP_IDF_PATH}/components/mbedtls/mbedtls" "$ENV{IDF_PATH}/components/mbedtls/mbedtls")
  if(NOT tpp_psa AND EXISTS "${tpp_dir}/tf-psa-crypto/core/psa_crypto.c")
    set(tpp_psa "${tpp_dir}/tf-psa-crypto")
  endif()
endforeach()
if(NOT tpp_psa)
  if(TPP_FW_LINK_KEY_C)
    message(FATAL_ERROR "This project has encryption on, and there is no Mbed TLS 4 to build it with. Set -DTPP_MBEDTLS4_DIR=<folder with tf-psa-crypto>, or the variable TPP_IDF_PATH to ESP-IDF 6.1, which has one.")
  endif()
  message(STATUS "firmware: no Mbed TLS 4 (TPP_MBEDTLS4_DIR), so no crypto interface is built: a program that asks for one does not link")
  return()
endif()

# ESP-IDF's copy of the library includes two headers under names that only ESP-IDF has; on a computer they are the library's own private headers.
foreach(tpp_header bignum ecp)
  file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/names/mbedtls/${tpp_header}.h" "#define MBEDTLS_DECLARE_PRIVATE_IDENTIFIERS\n#include \"mbedtls/private/${tpp_header}.h\"\n")
endforeach()
file(GLOB tpp_psa_srcs CONFIGURE_DEPENDS "${tpp_psa}/core/*.c" "${tpp_psa}/drivers/builtin/src/*.c" "${tpp_psa}/platform/*.c")
add_library(tpp_firmware_mbedtls STATIC ${tpp_psa_srcs} "${tpp_psa}/utilities/constant_time.c" src/random_host.c)
target_include_directories(tpp_firmware_mbedtls SYSTEM PUBLIC "${tpp_psa}/include" "${tpp_psa}/drivers/builtin/include")
target_include_directories(tpp_firmware_mbedtls PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/names" "${tpp_psa}/core" "${tpp_psa}/dispatch" "${tpp_psa}/drivers/builtin/src" "${tpp_psa}/extras" "${tpp_psa}/platform" "${tpp_psa}/utilities")
target_compile_definitions(tpp_firmware_mbedtls PUBLIC "TF_PSA_CRYPTO_CONFIG_FILE=\"${CMAKE_CURRENT_SOURCE_DIR}/src/host_config.h\"")
target_compile_options(tpp_firmware_mbedtls PRIVATE -w) # the library's own warnings are not ours to fix

add_library(tpp_firmware_crypto STATIC src/psa.c)
target_include_directories(tpp_firmware_crypto PUBLIC include)
target_link_libraries(tpp_firmware_crypto PUBLIC tpp_link_state tpp_link_headers PRIVATE tpp_firmware_mbedtls tpp_firmware_warnings)
if(TPP_FW_LINK_KEY_C) # the key of the project: encryption.cmake
  target_sources(tpp_firmware_crypto PRIVATE "${TPP_FW_LINK_KEY_C}")
endif()
