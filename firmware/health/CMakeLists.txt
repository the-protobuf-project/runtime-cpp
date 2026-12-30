# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The health module of the firmware library (docs/layout.md): the life states, the retained block, the fault counts and the log ring.
tpp_firmware_module(health src/counts.cpp src/kept_log.cpp src/life.cpp src/log_ring.cpp src/retained.cpp)
