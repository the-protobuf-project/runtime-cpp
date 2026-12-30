// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/device/src/device_commands.cpp device_commands.cpp: ExecuteCommand: the
 * radio rule, the commands that only read, the batch, and the answer to a command nobody
 * knows. @ingroup fw_device */
#include "device_rules.hpp"
#include "device_steps.hpp"

namespace tpp::fw {
namespace d = device;
namespace {
/// True when the request, or a step of its batch, changes something. @param in the
/// request @return true when it writes
bool Changes(const DeviceService::Request& in) {
  if (in.which_command != tpp_firmware_v1_ExecuteCommandRequest_batch_tag) {
    return d::Writes(in.which_command);
  }
  for (std::uint32_t i = 0; i < in.command.batch.steps_count; ++i) {
    if (d::Writes(in.command.batch.steps[i].which_command)) {
      return true;
    }
  }
  return false;
}
/// supported: one flag for each command, from the rows. @param c the flags @param able
/// what the board and the program can do
void Flags(tpp_firmware_v1_SupportedCommands& c, const DeviceService::Able& able) {
  c.describe = d::Served(tpp_firmware_v1_SupportedCommands_describe_tag);
  c.supported = d::Served(tpp_firmware_v1_SupportedCommands_supported_tag);
  c.pin_setup = d::Served(tpp_firmware_v1_SupportedCommands_pin_setup_tag);
  c.pin_write = d::Served(tpp_firmware_v1_SupportedCommands_pin_write_tag);
  c.pin_read = d::Served(tpp_firmware_v1_SupportedCommands_pin_read_tag);
  c.pin_watch = d::Served(tpp_firmware_v1_SupportedCommands_pin_watch_tag);
  c.analog_read = d::Served(tpp_firmware_v1_SupportedCommands_analog_read_tag);
  c.pwm_write = d::Served(tpp_firmware_v1_SupportedCommands_pwm_write_tag);
  c.setting_list = d::Served(tpp_firmware_v1_SupportedCommands_setting_list_tag);
  c.setting_read = d::Served(tpp_firmware_v1_SupportedCommands_setting_read_tag);
  c.setting_write = d::Served(tpp_firmware_v1_SupportedCommands_setting_write_tag);
  c.settings_reset = d::Served(tpp_firmware_v1_SupportedCommands_settings_reset_tag);
  c.health = d::Served(tpp_firmware_v1_SupportedCommands_health_tag);
  c.log_read = d::Served(tpp_firmware_v1_SupportedCommands_log_read_tag);
  c.log_level = d::Served(tpp_firmware_v1_SupportedCommands_log_level_tag);
  c.restart = d::Served(tpp_firmware_v1_SupportedCommands_restart_tag);
  c.batch = d::Served(tpp_firmware_v1_SupportedCommands_batch_tag);
  c.analog_read = c.analog_read && able.adc;
  c.pwm_write = c.pwm_write && able.pwm;
  c.setting_list = c.setting_list && able.settings;
  c.setting_read = c.setting_read && able.settings;
  c.setting_write = c.setting_write && able.settings;
  c.settings_reset = c.settings_reset && able.settings;
}

/// True for a command that only tells what the device is and how it is doing. @param tag
/// the number of the command @return true for describe, supported, health and log_read
bool Tells(std::uint32_t tag) {
  return tag == tpp_firmware_v1_ExecuteCommandRequest_describe_tag ||
         tag == tpp_firmware_v1_ExecuteCommandRequest_supported_tag ||
         tag == tpp_firmware_v1_ExecuteCommandRequest_health_tag ||
         tag == tpp_firmware_v1_ExecuteCommandRequest_log_read_tag;
}
}  // namespace

link::Status DeviceService::execute(const Request& in,
                                    const link::Reply<Response>& reply) {
  const bool unowned = runner_->life() == Life::Unclaimed || runner_->needs_owner();
  const bool telling = claim_ != nullptr && claim_->locked() &&
                       Tells(in.which_command);  // its owner may ask why it does not run
  if (unowned && !telling &&
      in.which_command != tpp_firmware_v1_ExecuteCommandRequest_claim_tag) {
    return reply.fail(link::Rpc::FailedPrecondition).ok() ? link::Status::Ok
                                                          : link::Status::Busy;
  }
  if (reach_ == Reach::Radio && !info_.open_radio && Changes(in)) {
    ++refusals_;
    log.add(LogLevel::Warn, "refused over the radio",
            static_cast<std::int32_t>(in.which_command));
    return reply.fail(static_cast<link::Rpc>(code::kPermissionDenied)).ok()
               ? link::Status::Ok
               : link::Status::Busy;  // Link has no name for 7 yet
  }
  asked_at_ = UINT64_MAX;
  Response out = tpp_firmware_v1_ExecuteCommandResponse_init_zero;
  answer(in, out);
  if (!reply.ok(out).ok()) {
    return link::Status::Busy;  // Link has no place for the answer: the host asks again,
                                // and every command may run twice
  }
  if (asked_at_ != UINT64_MAX) {
    restart_at_ = asked_at_;  // only when the host will hear of it
  }
  return link::Status::Ok;
}

void DeviceService::answer(const Request& in, Response& out) {
  out.which_reply = in.which_command;  // a reply has the number of its command
  auto& r = out.reply;
  switch (in.which_command) {
    case tpp_firmware_v1_ExecuteCommandRequest_describe_tag:
      return describe(r.describe);
    case tpp_firmware_v1_ExecuteCommandRequest_supported_tag:
      r.supported.has_commands = true;
      Flags(r.supported.commands, able());
      r.supported.commands.claim = claim_ != nullptr;
      return;
    case tpp_firmware_v1_ExecuteCommandRequest_claim_tag:
      return d::Finish(r.claim, take_claim());
    case tpp_firmware_v1_ExecuteCommandRequest_setting_list_tag:
      return d::Finish(r.setting_list, list(in.command.setting_list, r.setting_list));
    case tpp_firmware_v1_ExecuteCommandRequest_health_tag:
      return health(r.health);
    case tpp_firmware_v1_ExecuteCommandRequest_log_read_tag:
      return d::Finish(r.log_read, lines(in.command.log_read, r.log_read));
    case tpp_firmware_v1_ExecuteCommandRequest_batch_tag:
      return d::Finish(r.batch, batch(in.command.batch, r.batch));
    default:
      break;
  }
  if (step(in.which_command, in.command, r)) {
    return;
  }
  out.which_reply = tpp_firmware_v1_ExecuteCommandResponse_unknown_tag;
  d::Finish(r.unknown, d::kUnknown);
}

Ending DeviceService::take_claim() {
  if (claim_ == nullptr) {
    return d::kNotHere;  // in Safe the claim is taken too, and the device stays in Safe
  }
  const ClaimAnswer a = take_claim_(*claim_);
  return {static_cast<std::uint8_t>(a.status), a.text};
}

Ending DeviceService::batch(const tpp_firmware_v1_BatchCommand& in,
                            tpp_firmware_v1_BatchReply& out) {
  if (in.steps_count == 0) {
    return {code::kInvalidArgument, "a batch has 1 to 4 steps"};
  }
  out.results_count = in.steps_count;
  for (std::uint32_t i = 0; i < in.steps_count; ++i) {
    out.results[i].which_reply = in.steps[i].which_command;
    if (step(in.steps[i].which_command, in.steps[i].command, out.results[i].reply)) {
      continue;
    }
    out.results[i].which_reply = tpp_firmware_v1_BatchResult_unknown_tag;
    d::Finish(out.results[i].reply.unknown, d::kUnknown);
  }
  return {};
}

void DeviceService::describe(tpp_firmware_v1_DescribeReply& out) const {
  d::Say(out.board, info_.board);
  d::Say(out.chip, info_.chip);
  d::Say(out.framework, info_.framework);
  d::Say(out.build, info_.build);
  d::Say(out.firmware_version, info_.version);
  out.reset_reason = d::ReasonOf(runner_->boot_info().reason);
  out.life_state = d::LifeOf(runner_->life());
  const std::uint64_t up = runner_->now() - began_at_;
  out.has_uptime = true;
  out.uptime.seconds = static_cast<std::int64_t>(up / 1000u);
  out.uptime.nanos = static_cast<std::int32_t>(up % 1000u) * 1000000;
}

void DeviceService::health(tpp_firmware_v1_HealthReply& out) const {
  out.reset_reason = d::ReasonOf(runner_->boot_info().reason);
  out.has_restarts = true;
  out.restarts.power_on = counts_.restarts(TPP_HW_RESET_POWER_ON);
  out.restarts.software = counts_.restarts(TPP_HW_RESET_SOFTWARE);
  out.restarts.watchdog = counts_.restarts(TPP_HW_RESET_WATCHDOG);
  out.restarts.brown_out = counts_.restarts(TPP_HW_RESET_BROWNOUT);
  out.restarts.panic = counts_.restarts(TPP_HW_RESET_CRASH);
  out.restarts.wake = counts_.restarts(TPP_HW_RESET_WAKE);
  out.link_losses = counts_.link_losses();
  out.dropped_posts = d::Count(runner_->dropped_posts());
  out.store_failures = d::Count(store_failures());
  const std::uint32_t bad = faulty();
  constexpr std::size_t kNames = sizeof out.faulty_parts / sizeof out.faulty_parts[0];
  for (std::size_t i = 0;
       i < info_.parts.size() && i < 32u && out.faulty_parts_count < kNames; ++i) {
    if ((bad >> i & 1u) != 0) {
      d::Say(out.faulty_parts[out.faulty_parts_count++], info_.parts[i].name);
    }
  }
}

Ending DeviceService::lines(const tpp_firmware_v1_LogReadCommand& in,
                            tpp_firmware_v1_LogReadReply& out) const {
  if (in.last_sequence < 0) {
    return {code::kOutOfRange, "last_sequence is negative"};
  }
  if (in.max_lines < 1 || in.max_lines > 3) {
    return {code::kOutOfRange, "max_lines is 1 to 3"};
  }
  std::uint32_t last = static_cast<std::uint32_t>(in.last_sequence);
  const LogEntry* e = log.after(last);
  for (; e != nullptr && static_cast<std::int32_t>(out.lines_count) < in.max_lines;
       e = log.after(last)) {
    tpp_firmware_v1_LogLine& line = out.lines[out.lines_count++];
    line.sequence = d::Count(e->sequence);
    line.level = static_cast<tpp_firmware_v1_LogLevel>(e->level);
    (void)LogRing::Print(*e, line.text);
    last = e->sequence;
  }
  return {};
}

}  // namespace tpp::fw
