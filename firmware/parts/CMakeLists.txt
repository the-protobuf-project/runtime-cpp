# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The parts module of the firmware library (docs/layout.md): the parts on pins and the wiring table.
tpp_firmware_module(parts src/analog_sensor.cpp src/dimmer.cpp src/parts.cpp src/rgb_led.cpp src/wiring.cpp)
