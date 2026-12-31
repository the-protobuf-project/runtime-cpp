// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/src/identity.cpp identity.cpp: tpp_hw_device_id on the simulated
 * chip: the id that the test set, kTestDeviceId at first. @ingroup fw_hw */
#include <algorithm>
#include <cstdint>

#include "tpp/hw_sim_identity.hpp"
#include "tpp/link/codes.h"

namespace tpp::fw::sim {
namespace {

/// The id of the chip: kept over reset() and every restart.
DeviceId g_id = kTestDeviceId;
/// True while tpp_hw_device_id fails.
bool g_broken = false;

}  // namespace

void set_device_id(const DeviceId& id) {
  g_id = id;
}

void break_device_id(bool broken) {
  g_broken = broken;
}

}  // namespace tpp::fw::sim

extern "C" int32_t tpp_hw_device_id(uint8_t out[TPP_HW_DEVICE_ID_SIZE]) {
  using tpp::fw::sim::g_broken;
  using tpp::fw::sim::g_id;
  std::fill_n(out, TPP_HW_DEVICE_ID_SIZE, std::uint8_t{0});
  if (g_broken) {
    return TPP_LINK_E_IO;
  }
  std::copy(g_id.begin(), g_id.end(), out);
  return TPP_LINK_OK;
}
