// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/device/src/device_settings.cpp device_settings.cpp: the commands on
 * settings, and the events of a change and of a store that fails. A value is never
 * written to the log: it could be a secret, or become one. @ingroup fw_device */
#include <algorithm>

#include "device_rules.hpp"

namespace tpp::fw {
namespace d = device;
namespace {
/// A value as the proto has it. @param v the value @return the value of the proto; none
/// for SettingKind::None
tpp_firmware_v1_SettingValue ToProto(const SettingValue& v) {
  tpp_firmware_v1_SettingValue out = tpp_firmware_v1_SettingValue_init_zero;
  switch (v.kind) {
    case SettingKind::None:
      break;
    case SettingKind::Flag:
      out.which_value = tpp_firmware_v1_SettingValue_flag_tag;
      out.value.flag = v.number != 0;
      break;
    case SettingKind::Unsigned:
      out.which_value = tpp_firmware_v1_SettingValue_unsigned_value_tag;
      out.value.unsigned_value = v.number;
      break;
    case SettingKind::Signed:
      out.which_value = tpp_firmware_v1_SettingValue_signed_value_tag;
      out.value.signed_value = static_cast<std::int32_t>(v.number);
      break;
    case SettingKind::Bytes:
      out.which_value = tpp_firmware_v1_SettingValue_bytes_value_tag;
      out.value.bytes_value.size = v.size;
      std::memcpy(out.value.bytes_value.bytes, v.bytes, v.size);
      break;
  }
  return out;
}
/// A value from the wire. A member that this firmware does not know is no value.
/// @param in the value of the wire @return the value; SettingKind::None when it is none
SettingValue FromProto(const tpp_firmware_v1_SettingValue& in) {
  SettingValue v;
  switch (in.which_value) {
    case tpp_firmware_v1_SettingValue_flag_tag:
      v.kind = SettingKind::Flag, v.number = in.value.flag ? 1 : 0;
      break;
    case tpp_firmware_v1_SettingValue_unsigned_value_tag:
      v.kind = SettingKind::Unsigned, v.number = in.value.unsigned_value;
      break;
    case tpp_firmware_v1_SettingValue_signed_value_tag:
      v.kind = SettingKind::Signed, v.number = in.value.signed_value;
      break;
    case tpp_firmware_v1_SettingValue_bytes_value_tag:
      static_assert(sizeof in.value.bytes_value.bytes == SettingValue::kMaxBytes,
                    "the proto's bound of the bytes");
      v.kind = SettingKind::Bytes;
      v.size = static_cast<std::uint8_t>(
          std::min<std::size_t>(in.value.bytes_value.size, SettingValue::kMaxBytes));
      std::memcpy(v.bytes, in.value.bytes_value.bytes, v.size);
      break;
    default:
      break;
  }
  return v;
}
}  // namespace

Ending DeviceService::list(const tpp_firmware_v1_SettingListCommand& in,
                           tpp_firmware_v1_SettingListReply& out) {
  if (settings_ == nullptr) {
    return d::kNotHere;
  }
  if (in.last_number < 0) {
    return {code::kOutOfRange, "last_number is negative"};
  }
  constexpr std::size_t kPage = sizeof out.entries / sizeof out.entries[0];
  Ending worst;
  std::int32_t last = in.last_number;
  std::int32_t next = settings_->after(last);
  for (; next != 0 && out.entries_count < kPage; next = settings_->after(last)) {
    tpp_firmware_v1_SettingEntry& entry = out.entries[out.entries_count++];
    entry.number = last = next;
    if (settings_->secret(next)) {
      continue;  // its number, so that a host can write it, and no value
    }
    SettingValue v;
    if (const Ending e = settings_->read(next, v); !e.ok()) {
      worst = e;
    }
    entry.has_value = true;
    entry.value = ToProto(v);
  }
  out.next_number = next != 0 ? last : 0;
  return worst;
}

Ending DeviceService::setting(const tpp_firmware_v1_SettingReadCommand& in,
                              tpp_firmware_v1_SettingReadReply& out) {
  if (settings_ == nullptr) {
    return d::kNotHere;
  }
  SettingValue v;
  const Ending e = settings_->read(in.number, v);
  if (v.kind == SettingKind::None) {
    return e;  // no such setting, or a secret one
  }
  out.has_value = true;
  out.value = ToProto(v);
  return e;
}

Ending DeviceService::keep(const tpp_firmware_v1_SettingWriteCommand& in) {
  if (settings_ == nullptr) {
    return d::kNotHere;
  }
  settings_->clock(runner_->now());
  const Ending e =
      settings_->write(in.number, in.has_value ? FromProto(in.value) : SettingValue{});
  if (e.ok()) {
    log.add(LogLevel::Info, "setting written", in.number);
  }
  return e;
}

Ending DeviceService::defaults() {
  if (settings_ == nullptr) {
    return d::kNotHere;
  }
  settings_->clock(runner_->now());
  const Ending e = settings_->reset();
  if (e.ok()) {
    log.add(LogLevel::Info, "settings reset");
  }
  return e;
}

std::uint32_t DeviceService::store_failures() const {
  return settings_ != nullptr ? settings_->failures()
         : claim_ != nullptr  ? claim_->failures()
                              : 0;
}

void DeviceService::look_at_store(std::uint64_t now) {
  const std::uint32_t failures = store_failures();
  if (failures == store_told_ || now < store_quiet_) {
    return;
  }
  store_told_ = failures;
  store_quiet_ = now + kStoreQuietMs;  // a store that fails at each question of a host
                                       // does not fill the log and the link
  store_waiting_ = true;
  log.add(LogLevel::Error, "store failures", d::Count(failures));
}

bool DeviceService::publish_settings(std::uint64_t now) {
  while (settings_ != nullptr && settings_->changed() != 0) {
    const std::int32_t number = settings_->changed();
    const SettingValue v = settings_->value(
        number);  // the newest value: a change that found no room is told once
    Event e = tpp_firmware_v1_PublishEventRequest_init_zero;
    e.which_event = tpp_firmware_v1_PublishEventRequest_setting_changed_tag;
    e.event.setting_changed.number = number;
    e.event.setting_changed.has_value = true;
    e.event.setting_changed.value = ToProto(v);
    if (!send(e, now)) {
      return false;
    }
    settings_->told(number);
  }
  return true;
}

}  // namespace tpp::fw
