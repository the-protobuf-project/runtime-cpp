// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/device/src/device_rules.hpp device_rules.hpp: one row for each command
 * that the standard service knows, and the small helpers of its answers. Private to the
 * service. @ingroup fw_device */
#ifndef TPP_FIRMWARE_DEVICE_SRC_DEVICE_RULES_HPP_
#define TPP_FIRMWARE_DEVICE_SRC_DEVICE_RULES_HPP_

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "tpp/firmware/device_service.hpp"

namespace tpp::fw::device {

/// What the service knows of one command. To add a command: a row here, and its line in
/// device_steps.hpp.
struct CommandRow {
  /// The number of the member in ExecuteCommandRequest, BatchStep and SupportedCommands.
  std::uint32_t tag;
  /// This firmware does it. False: the answer is "not supported here", and supported says
  /// no. DeviceService::able has what depends on the board and the program.
  bool served;
  /// It changes something, so a radio may not ask for it (updates-and-security.md 13.3).
  bool writes;
};

/// Every command.
inline constexpr CommandRow kCommands[] = {
    {tpp_firmware_v1_ExecuteCommandRequest_describe_tag, true, false},
    {tpp_firmware_v1_ExecuteCommandRequest_supported_tag, true, false},
    {tpp_firmware_v1_ExecuteCommandRequest_pin_setup_tag, true, true},
    {tpp_firmware_v1_ExecuteCommandRequest_pin_write_tag, true, true},
    {tpp_firmware_v1_ExecuteCommandRequest_pin_read_tag, true, false},
    {tpp_firmware_v1_ExecuteCommandRequest_pin_watch_tag, true, true},
    {tpp_firmware_v1_ExecuteCommandRequest_analog_read_tag, true, false},
    {tpp_firmware_v1_ExecuteCommandRequest_pwm_write_tag, true, true},
    {tpp_firmware_v1_ExecuteCommandRequest_setting_list_tag, true, false},
    {tpp_firmware_v1_ExecuteCommandRequest_setting_read_tag, true, false},
    {tpp_firmware_v1_ExecuteCommandRequest_setting_write_tag, true, true},
    {tpp_firmware_v1_ExecuteCommandRequest_settings_reset_tag, true, true},
    {tpp_firmware_v1_ExecuteCommandRequest_health_tag, true, false},
    {tpp_firmware_v1_ExecuteCommandRequest_log_read_tag, true, false},
    {tpp_firmware_v1_ExecuteCommandRequest_log_level_tag, true, true},
    {tpp_firmware_v1_ExecuteCommandRequest_restart_tag, true, true},
    {tpp_firmware_v1_ExecuteCommandRequest_claim_tag, true,
     false},  // the one change that a radio may ask for: a phone sets up a new device.
              // Served when the claim is on
    {tpp_firmware_v1_ExecuteCommandRequest_batch_tag, true,
     false},  // it writes when one of its steps does
};

/// The row of a command, or null for one that this firmware has never heard of.
/// @param tag the number of the command @return the row, or null
constexpr const CommandRow* RowOf(std::uint32_t tag) {
  for (const CommandRow& row : kCommands) {
    if (row.tag == tag) {
      return &row;
    }
  }
  return nullptr;
}
/// True when the device does the command. @param tag the number of the command @return
/// true when it is served
constexpr bool Served(std::uint32_t tag) {
  const CommandRow* row = RowOf(tag);
  return row != nullptr && row->served;
}
/// True when the command changes something. A command that is not known answers "unknown"
/// and changes nothing. @param tag the number of the command @return true when it writes
constexpr bool Writes(std::uint32_t tag) {
  const CommandRow* row = RowOf(tag);
  return row != nullptr && row->writes;
}

/// A command of the proto that this firmware does not do.
inline constexpr Ending kNotHere{code::kUnimplemented, "not supported here"};
/// A command that this firmware has never heard of.
inline constexpr Ending kUnknown{code::kUnimplemented, "unknown command"};

/// The number of an enum of the wire. A peer can send any number, so it is read as a
/// number and never as the enum. @param value the enum of the wire @return its number
template <class E> int Number(const E& value) {
  static_assert(sizeof(E) == sizeof(int), "nanopb's enums are ints here");
  int n = 0;
  std::memcpy(&n, &value, sizeof n);
  return n;
}
/// Copies text into a text field, cut to what the field holds. @param field the text
/// field @param text the text
template <std::size_t N> void Say(char (&field)[N], const char* text) {
  std::size_t i = 0;
  for (; text[i] != '\0' && i + 1 < N; ++i) {
    field[i] = text[i];
  }
  field[i] = '\0';
}
/// Puts an ending into the status and the text of a reply. @param reply the reply
/// @param ending the ending
template <class Reply> void Finish(Reply& reply, const Ending& ending) {
  reply.status = static_cast<google_rpc_Code>(ending.code);
  Say(reply.text, ending.text);
}
/// The milliseconds of a Duration from 0 to max_s seconds, a part of one rounded up.
/// False when it is outside. @param d the Duration
/// @param max_s the most seconds @param ms where the milliseconds are put @return true
/// when d is inside
constexpr bool Millis(const google_protobuf_Duration& d, std::int64_t max_s,
                      std::uint64_t& ms) {
  if (d.seconds < 0 || d.seconds > max_s || d.nanos < 0 || d.nanos > 999999999 ||
      (d.seconds == max_s && d.nanos > 0)) {
    return false;
  }
  ms = static_cast<std::uint64_t>(d.seconds) * 1000u +
       (static_cast<std::uint64_t>(d.nanos) + 999999u) / 1000000u;
  return true;
}
/// The reset reason as the proto says it. A reset by the pin and an unknown one have no
/// number there. @param reason the reset reason of the chip @return the reason of the
/// proto
constexpr tpp_firmware_v1_ResetReason ReasonOf(tpp_hw_reset reason) {
  switch (reason) {
    case TPP_HW_RESET_POWER_ON:
      return tpp_firmware_v1_ResetReason_RESET_REASON_POWER_ON;
    case TPP_HW_RESET_SOFTWARE:
      return tpp_firmware_v1_ResetReason_RESET_REASON_SOFTWARE;
    case TPP_HW_RESET_WATCHDOG:
      return tpp_firmware_v1_ResetReason_RESET_REASON_WATCHDOG;
    case TPP_HW_RESET_BROWNOUT:
      return tpp_firmware_v1_ResetReason_RESET_REASON_BROWN_OUT;
    case TPP_HW_RESET_CRASH:
      return tpp_firmware_v1_ResetReason_RESET_REASON_PANIC;
    case TPP_HW_RESET_WAKE:
      return tpp_firmware_v1_ResetReason_RESET_REASON_WAKE;
    default:
      return tpp_firmware_v1_ResetReason_RESET_REASON_UNSPECIFIED;
  }
}
/// The life state as the proto says it: the same order, from 1. @param life the life
/// state of the runner @return the life state of the proto
constexpr tpp_firmware_v1_LifeState LifeOf(Life life) {
  return static_cast<tpp_firmware_v1_LifeState>(static_cast<int>(life) + 1);
}
static_assert(LifeOf(Life::Boot) == tpp_firmware_v1_LifeState_LIFE_STATE_BOOT &&
                  LifeOf(Life::Running) == tpp_firmware_v1_LifeState_LIFE_STATE_RUNNING &&
                  LifeOf(Life::Safe) == tpp_firmware_v1_LifeState_LIFE_STATE_SAFE,
              "the life states of the library and of the proto are in the same order");
/// A counter as an int32 of the proto. @param n the counter @return n, or the largest
/// int32 when n is larger
constexpr std::int32_t Count(std::uint32_t n) {
  return n > 0x7FFFFFFFu ? 0x7FFFFFFF : static_cast<std::int32_t>(n);
}

}  // namespace tpp::fw::device

#endif  // TPP_FIRMWARE_DEVICE_SRC_DEVICE_RULES_HPP_
