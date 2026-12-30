# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The settings module of the firmware library (docs/layout.md): the settings, the write budget, the kept values.
tpp_firmware_module(settings src/kept.cpp src/settings.cpp src/settings_change.cpp src/settings_read.cpp src/settings_told.cpp src/settings_wire.cpp src/write_budget.cpp)
