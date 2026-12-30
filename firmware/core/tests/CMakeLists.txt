# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the core module (the runner: boot, restarts, the safe levels, the watchdog, posts, the link, the hold times), over the support of firmware/testing.
foreach(t alarms_test changes_test boot_test restart_test safe_test watchdog_test post_sleep_test post_test e2e_test listener_test hold_test peer_test)
  tpp_firmware_test(${t})
endforeach()
foreach(t close_test refused_wiring_test early_session_test drop_test)  # what an independent review found
  tpp_firmware_test(${t})
endforeach()

if(TARGET tpp_link_bluetooth_fake)  # Link's own tests are built too, with googletest: the runner over their fake Bluetooth stack
  tpp_firmware_test(bluetooth_test)
  target_link_libraries(firmware_bluetooth_test PRIVATE tpp_link_bluetooth_fake)
  set_tests_properties(firmware_bluetooth_test PROPERTIES TIMEOUT 60)  # real time: about 2 s
endif()
