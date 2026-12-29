# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the parts module (the parts on the simulated chip, the colours, the wiring table, the PWM range), over the support of firmware/testing.
foreach(t parts_test analog_test colour_test colour_wheel_test dimmer_test rgb_test wiring_test pwm_range_test)
  tpp_firmware_test(${t})
endforeach()
