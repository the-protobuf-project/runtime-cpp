// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/include/tpp/firmware/settings/settings_gate.hpp
 * settings_gate.hpp: what the standard service asks of the settings (settings.hpp). The
 * service knows only this, so a program with no settings links neither them nor the
 * store. @ingroup fw_settings */
#ifndef TPP_FIRMWARE_SETTINGS_GATE_HPP_
#define TPP_FIRMWARE_SETTINGS_GATE_HPP_

#include <cstdint>

#include "tpp/firmware/common/ending.hpp"

namespace tpp::fw {

/// The type of a setting: the member of the proto's SettingValue that carries it.
enum class SettingKind : std::uint8_t {
  None,      ///< No value.
  Flag,      ///< flag: yes or no.
  Unsigned,  ///< unsigned_value: 0 to 4294967295.
  Signed,    ///< signed_value: a number of 32 bits, or an enum.
  Bytes,     ///< bytes_value: at most 16 bytes.
};

/// One value of a setting.
struct SettingValue {
  static constexpr std::uint8_t kMaxBytes = 16;  ///< The most bytes of a value.
  SettingKind kind = SettingKind::None;          ///< Which of the members below counts.
  std::int64_t number = 0;                       ///< The number; 0 or 1 for a flag.
  std::uint8_t size = 0;                         ///< The bytes that count.
  std::uint8_t bytes[kMaxBytes]{};               ///< The bytes.
  /// True when both are the same value. @param other the other value @return true when
  /// both are the same value
  bool operator==(const SettingValue& other) const {
    bool same = kind == other.kind && number == other.number && size == other.size;
    for (std::uint8_t i = 0; same && i < size && i < kMaxBytes; ++i) {
      same = bytes[i] == other.bytes[i];
    }
    return same;
  }
};

/// The settings, by number. Every call comes on the runner's task. A value is never
/// logged by who answers these calls.
class SettingsGate {
 public:
  /// The number of the first setting after this one, or 0 when there is none: 0 gives the
  /// first setting. @param number the number of a setting, 0 for before the first @return
  /// the number of the first setting after this one, or 0 when there is none
  virtual std::int32_t after(std::int32_t number) const = 0;
  /// True when the setting may be written and is never told: not in a reply, not in an
  /// event, not in the log. @param number the number of the setting @return true when the
  /// setting may be written and is never told
  virtual bool secret(std::int32_t number) const = 0;
  /// The value that holds now, as far as it is known, a secret one too. A store that
  /// failed is not asked again, so an event that waits cannot cause the next failure.
  /// @param number the number of the setting @return the value now
  virtual SettingValue value(std::int32_t number) = 0;
  /// Reads the value that holds now, for a host. A secret one is PERMISSION_DENIED and
  /// leaves out alone. When the store is damaged, fails, or has a record of a newer
  /// firmware, the answer says so and out is the default, or the last value that was
  /// known. @param number the number of the setting @param out receives the value @return
  /// how the read ended
  virtual Ending read(std::int32_t number, SettingValue& out) = 0;
  /// Checks a value and keeps it. OK means that it is in the store and survives a power
  /// cut. After any other answer the old value holds, but for one: INTERNAL, "maybe done:
  /// store failed", when the store failed and cannot be read. The running program then
  /// goes on with the old value, and the flash has the old one or the new one. The next
  /// read or write that reaches the store finds out, and tells a new value as a change. A
  /// record of a newer firmware is not overwritten: FAILED_PRECONDITION until a reset.
  /// @param number the number of the setting @param value the value @return how the write
  /// ended
  virtual Ending write(std::int32_t number, const SettingValue& value) = 0;
  /// Removes every stored value, also one of a newer firmware: each setting has its
  /// default again. The application is not asked. The owner of the device is no setting
  /// and stays. The settings of the product and the hold time of the claim are two values
  /// in the store, which are erased one after the other: when the second one fails, or
  /// the power goes between them, the product's settings have their defaults and the hold
  /// time stays. The answer is then an error that says "reset only in part"; another
  /// reset finishes it. @return how the reset ended
  virtual Ending reset() = 0;
  /// The time now, in milliseconds since the start. A change may cost a flash write, and
  /// those are limited: RESOURCE_EXHAUSTED until time has passed. @param now the time
  /// now, in ms
  virtual void clock(std::uint64_t now) = 0;
  /// When clock() wants to be called again, so that a restart that nobody announced loses
  /// little of the waiting time. UINT64_MAX: not needed. @return when clock() wants to be
  /// called again
  virtual std::uint64_t clock_due() const = 0;
  /// The number of a setting that changed and whose event was not sent, or 0. Never a
  /// secret one. @return the number of a setting that changed and whose event was not
  /// sent, or 0
  virtual std::int32_t changed() const = 0;
  /// The event of this setting was sent. @param number the number of the setting
  virtual void told(std::int32_t number) = 0;
  /// How many times the store failed since the start. @return how many times the store
  /// failed since the start
  virtual std::uint32_t failures() const = 0;

 protected:
  /// The settings are not deleted through this type.
  ~SettingsGate() = default;
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_SETTINGS_GATE_HPP_
