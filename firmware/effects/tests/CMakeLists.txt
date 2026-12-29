# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The tests of the effects module (Fade and Glow), over the support of firmware/testing.
foreach(t fade_test glow_test)
  tpp_firmware_test(${t})
endforeach()
