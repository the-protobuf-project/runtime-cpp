# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the transport module (USB or Bluetooth, kept in the store), over the support of firmware/testing.
foreach(t transport_test)
  tpp_firmware_test(${t})
endforeach()
