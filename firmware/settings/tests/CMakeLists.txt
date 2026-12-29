# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the settings module (the settings, the write budget, the kept values), over the support of firmware/testing.
foreach(t settings_test settings_store_test settings_allowed_test settings_fault_test settings_doubt_test write_budget_test write_time_test kept_test)
  tpp_firmware_test(${t})
endforeach()
