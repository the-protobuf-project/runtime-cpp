// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/include/tpp/hw_sim_identity.hpp hw_sim_identity.hpp: the factory
 * id of the simulated chip (tpp/hw_identity.h). It is kTestDeviceId unless a test sets
 * another, and reset() and the restarts keep it, as a chip keeps its eFuses.
 * @ingroup fw_hw */
#ifndef TPP_HW_SIM_IDENTITY_HPP_
#define TPP_HW_SIM_IDENTITY_HPP_

#include <array>
#include <cstdint>

#include "tpp/hw_identity.h"

namespace tpp::fw::sim {

/// A device id, as tpp_hw_device_id gives it.
using DeviceId = std::array<std::uint8_t, TPP_HW_DEVICE_ID_SIZE>;

/// The id of the simulated chip until a test sets another: a MAC address with the locally
/// administered bit (02:...), so that it is no real device's, then zeros.
inline constexpr DeviceId kTestDeviceId = {0x02, 0x54, 0x50, 0x50, 0x00, 0x01};

/// Sets the factory id that tpp_hw_device_id gives from now on. @param id the id
void set_device_id(const DeviceId& id);
/// Makes tpp_hw_device_id fail with TPP_LINK_E_IO (true), or answer again (false).
/// @param broken true to make it fail
void break_device_id(bool broken);

}  // namespace tpp::fw::sim

#endif  // TPP_HW_SIM_IDENTITY_HPP_
