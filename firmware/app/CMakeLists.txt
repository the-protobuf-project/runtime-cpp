# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The app module of the firmware library (docs/layout.md): the C interface of tpp/firmware/app/app.h.
tpp_firmware_module(app src/app_c.cpp src/app_c_parts.cpp src/app_c_remembered.cpp src/app_c_settings.cpp src/app_c_transport.cpp)
