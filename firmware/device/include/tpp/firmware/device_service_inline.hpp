// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/device/include/tpp/firmware/device_service_inline.hpp
 * device_service_inline.hpp: the bodies of the small members of the standard service
 * (device_service_class.hpp): the setters, the count of refusals and the stop.
 * device_service.hpp includes it after device_service_class.hpp; it is documented there.
 * @ingroup fw_device
 */
#ifndef TPP_FIRMWARE_DEVICE_SERVICE_INLINE_HPP_
#define TPP_FIRMWARE_DEVICE_SERVICE_INLINE_HPP_

#include "tpp/firmware/device_service_class.hpp"

namespace tpp::fw {

/// The definition of DeviceService::claim_by (documented in device_service.hpp).
inline void DeviceService::claim_by(Claim& claim) {
  claim_ = &claim;
  take_claim_ = &AnswerClaim;  // named only here, so that a device with no claim links
                               // neither the claim nor the store
}

/// The definition of DeviceService::settings_by (documented in device_service.hpp).
inline void DeviceService::settings_by(SettingsGate& settings) {
  settings_ = &settings;
}

/// The definition of DeviceService::refusals (documented in device_service.hpp).
inline std::uint32_t DeviceService::refusals() const {
  return refusals_;
}

/// The definition of DeviceService::stopping (documented in device_service.hpp).
inline void DeviceService::stopping() {
  desk_.make_safe();
}

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_DEVICE_SERVICE_INLINE_HPP_
