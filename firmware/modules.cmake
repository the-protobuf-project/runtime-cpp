# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The modules of the firmware library, from the bottom (docs/layout.md): a module includes only the modules before it in this list. Each is a folder with
# include/tpp/firmware/<module>/, src/ and tests/. firmware/CMakeLists.txt and the ESP-IDF component (boards/esp32s3/tpp_firmware) both read this list, so a new
# module is one word here. crypto is not in it: its headers are public (crypto/include), its sources are built only with Link's protection (crypto/CMakeLists.txt).
set(TPP_FW_MODULES common parts health pins store core claim settings grant effects transport app)
