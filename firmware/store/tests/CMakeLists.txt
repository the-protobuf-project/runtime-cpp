# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the store module (the store alone, and the room an application leaves), over the support of firmware/testing.
foreach(t store_records_test store_test store_room_test)
  tpp_firmware_test(${t})
endforeach()
