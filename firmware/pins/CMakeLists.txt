# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The pins module of the firmware library (docs/layout.md): the pins that commands set up, their rules, and those remembered over a restart.
tpp_firmware_module(pins src/pin_desk.cpp src/pin_desk_analog.cpp src/pin_memory.cpp src/pin_rules.cpp)
