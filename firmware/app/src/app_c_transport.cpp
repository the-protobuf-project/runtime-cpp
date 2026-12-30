// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/src/app_c_transport.cpp app_c_transport.cpp: the two C functions of
 * tpp/firmware/app/app.h for the transport, over tpp::fw::UseBluetooth and
 * tpp::fw::OnBluetooth (transport.hpp). @ingroup fw_app */
#include "tpp/firmware/app/app.h"
#include "tpp/firmware/transport/transport.hpp"

int32_t tpp_fw_use_bluetooth(bool on) {
  return tpp::fw::UseBluetooth(on).value();
}
bool tpp_fw_on_bluetooth(void) {
  return tpp::fw::OnBluetooth();
}
