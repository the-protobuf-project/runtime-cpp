// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/transport/src/transport.cpp transport.cpp: the choice between the wire
 * and Bluetooth in the store. The two C functions of tpp/firmware/app/app.h for it are in
 * app/src/app_c_transport.cpp. @ingroup fw_transport */
#include "tpp/firmware/transport/transport.hpp"

namespace tpp::fw {
namespace {

/// The choice of the program, or null in a firmware that does not have both.
TransportChoice* g_choice = nullptr;

}  // namespace

TransportChoice::TransportChoice(Transport first) : first_(first), used_(first) {
  g_choice = this;
}

TransportChoice::~TransportChoice() {
  if (g_choice == this) {
    g_choice = nullptr;
  }
}

Transport TransportChoice::wanted() {
  std::uint32_t number = 0;
  if (store_.load_number(kKeyTransport, number) != Found::Value) {
    return first_;
  }
  if (number == static_cast<std::uint32_t>(Transport::Wire)) {
    return Transport::Wire;
  }
  if (number == static_cast<std::uint32_t>(Transport::Bluetooth)) {
    return Transport::Bluetooth;
  }
  return first_;
}

link::Status TransportChoice::want(Transport t) {
  return store_.save_u32(kKeyTransport, static_cast<std::uint32_t>(t));
}

link::Status UseBluetooth(bool on) {
  if (g_choice == nullptr) {
    return link::Status::Unsupported;
  }
  return g_choice->want(on ? Transport::Bluetooth : Transport::Wire);
}

bool OnBluetooth() {
  return g_choice != nullptr && g_choice->used() == Transport::Bluetooth;
}

}  // namespace tpp::fw
