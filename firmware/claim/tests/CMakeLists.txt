# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the claim module (the claim over a session and over its store), over the support of firmware/testing.
foreach(t claim_test claim_store_test claim_hold_test claim_clean_test owner_record_test)
  tpp_firmware_test(${t})
endforeach()
