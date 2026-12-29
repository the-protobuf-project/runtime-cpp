# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the crypto module: -DTPP_LINK_SECURITY=ON and an Mbed TLS 4 (crypto/CMakeLists.txt), Link's own protection. Over the support of firmware/testing.
if(TARGET tpp_firmware_crypto)
  tpp_firmware_test(secure_test)
  tpp_firmware_test(crypto_test)
  target_link_libraries(firmware_crypto_test PRIVATE tpp_firmware_mbedtls)
endif()
