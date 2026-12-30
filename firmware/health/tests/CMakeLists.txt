# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the health module (the life states, the retained block, the crash loop rule, the counts, the log ring and its kept lines), over the support of firmware/testing.
foreach(t life_test retained_test counts_test log_ring_test kept_log_test crash_test safe_mode_test)
  tpp_firmware_test(${t})
endforeach()
