// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/settings/src/settings_answers.hpp settings_answers.hpp: what the settings answer to a host when something is wrong. Private to the settings. @ingroup fw_settings */
#ifndef TPP_FIRMWARE_SRC_SETTINGS_ANSWERS_HPP_
#define TPP_FIRMWARE_SRC_SETTINGS_ANSWERS_HPP_

#include "tpp/firmware/common/ending.hpp"

namespace tpp::fw {

inline constexpr Ending kNoSetting{code::kNotFound, "no such setting"};                 ///< The number is no setting.
inline constexpr Ending kStoreFailed{code::kInternal, "the store failed"};              ///< The chip refused to read, write or remove a value.
inline constexpr Ending kDamaged{code::kDataLoss, "the store is damaged"};              ///< Bytes that fail their check: the defaults hold until the next write.
inline constexpr Ending kNewer{code::kFailedPrecondition, "kept by newer firmware"};     ///< A record of a later format: the defaults hold, and only a reset replaces it.
inline constexpr Ending kRefused{code::kFailedPrecondition, "the device refuses it"};   ///< settings_allowed() of the application said no.
inline constexpr Ending kAsking{code::kFailedPrecondition, "a change is under way"};    ///< settings_allowed() tried to change a setting.
inline constexpr Ending kTooOften{code::kResourceExhausted, "wait: one write a minute"};  ///< The allowance of flash writes is used up.
inline constexpr Ending kUnknown{code::kInternal, "maybe done: store failed"};           ///< The store failed in a write or a reset and cannot be read: the flash has the old value or the new one.
inline constexpr Ending kNotKept{code::kFailedPrecondition, "the claim is not kept"};    ///< The device has no owner in its flash: a value that is written now could reach the next one.

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_SRC_SETTINGS_ANSWERS_HPP_
