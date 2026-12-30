# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The core module of the firmware library (docs/layout.md): the runner, its alarms and hold times.
tpp_firmware_module(core src/alarms.cpp src/changes.cpp src/holds.cpp src/runner.cpp src/runner_claim.cpp src/runner_life.cpp src/runner_records.cpp)
