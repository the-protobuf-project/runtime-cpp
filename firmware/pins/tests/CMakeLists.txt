# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the pins module (the pin commands, and the pads after a crash), over the support of firmware/testing.
foreach(t pin_desk_test pin_desk_analog_test pads_test)
  tpp_firmware_test(${t})
endforeach()
