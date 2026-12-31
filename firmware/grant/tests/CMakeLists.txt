# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the grant module (the bytes of a grant and their checks, the kept grant), over the support of firmware/testing.
foreach(t grant_test grants_test)
  tpp_firmware_test(${t})
endforeach()
