// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/device/src/device_events.cpp device_events.cpp: what the device
 * publishes: started, a change of a watched pin, and faults. The topic is best effort:
 * Link may have no room (WouldBlock), and then the event waits here, the newest level of
 * a pin and one of each fault, and is tried again. @ingroup fw_device */
#include "device_rules.hpp"

namespace tpp::fw {
namespace {
/// How soon an event that found no room is tried again when Link says nothing.
constexpr std::uint64_t kRetryMs = 20;

/// A fault event. @param kind the kind of fault @param part the name of the part, or ""
/// @param text what happened @return the event
DeviceService::Event Fault(tpp_firmware_v1_FaultKind kind, const char* part,
                           const char* text) {
  DeviceService::Event e = tpp_firmware_v1_PublishEventRequest_init_zero;
  e.which_event = tpp_firmware_v1_PublishEventRequest_fault_tag;
  e.event.fault.kind = kind;
  device::Say(e.event.fault.part, part);
  device::Say(e.event.fault.text, text);
  return e;
}
}  // namespace

void DeviceService::record(const Record& record) {
  const std::uint32_t pin = record.what & 63u;
  if (!desk_.watched(static_cast<std::int32_t>(pin))) {
    return;  // the watch ended after the interrupt
  }
  take_level(pin, record.value != 0);
}

void DeviceService::look_at_pins() {
  for (std::uint32_t pin = 0; pin < 64u; ++pin) {
    std::int32_t level = 0;
    if (!desk_.watched(static_cast<std::int32_t>(pin)) ||
        !desk_.read(static_cast<std::int32_t>(pin), level).ok()) {
      continue;
    }
    if ((level != 0) != ((pins_high_ >> pin & 1u) != 0)) {
      take_level(pin, level != 0);
    }
  }
}

void DeviceService::take_level(std::uint32_t pin, bool high) {
  const std::uint64_t bit = std::uint64_t{1} << pin;
  pins_high_ = high ? pins_high_ | bit : pins_high_ & ~bit;
  if (send_pin(pin, high, runner_->now())) {
    pins_waiting_ &= ~bit;
  } else {
    pins_waiting_ |= bit;
  }
}

bool DeviceService::send(const Event& event, std::uint64_t now) {
  if (!open_) {
    return false;
  }
  const link::Status st = service_->PublishEvent().Send(event, now);
  if (st.ok()) {
    return true;
  }
  retry_at_ = now + kRetryMs;
  return false;
}

bool DeviceService::send_pin(std::uint32_t pin, bool high, std::uint64_t now) {
  Event e = tpp_firmware_v1_PublishEventRequest_init_zero;
  e.which_event = tpp_firmware_v1_PublishEventRequest_pin_changed_tag;
  e.event.pin_changed.pin = static_cast<std::int32_t>(pin);
  e.event.pin_changed.level =
      high ? tpp_firmware_v1_Level_LEVEL_HIGH : tpp_firmware_v1_Level_LEVEL_LOW;
  return send(e, now);
}

void DeviceService::publish(std::uint64_t now) {
  if (!open_) {
    retry_at_ = UINT64_MAX;  // nothing goes out before the next session: Open brings the
                             // next round
    return;
  }
  if (retry_at_ != UINT64_MAX && now < retry_at_) {
    return;
  }
  retry_at_ = UINT64_MAX;
  if (started_waiting_) {
    const BootInfo& boot = runner_->boot_info();
    Event e = tpp_firmware_v1_PublishEventRequest_init_zero;
    e.which_event = tpp_firmware_v1_PublishEventRequest_started_tag;
    e.event.started.reset_reason = device::ReasonOf(boot.reason);
    device::Say(e.event.started.firmware_version, info_.version);
    e.event.started.life_state = device::LifeOf(runner_->life());
    e.event.started.start_count =
        device::Count(boot.boots);  // since the last power on: there is no store yet that
                                    // would keep it longer
    if (!send(e, now)) {
      return;
    }
    started_waiting_ = false;
  }
  for (std::uint32_t i = 0; parts_waiting_ != 0 && i < info_.parts.size(); ++i) {
    if ((parts_waiting_ >> i & 1u) == 0) {
      continue;
    }
    if (!send(Fault(tpp_firmware_v1_FaultKind_FAULT_KIND_PART, info_.parts[i].name,
                    "the part failed"),
              now)) {
      return;
    }
    parts_waiting_ &= ~(std::uint32_t{1} << i);
  }
  if (overload_waiting_) {
    if (!send(Fault(tpp_firmware_v1_FaultKind_FAULT_KIND_OVERLOAD, "", "posts dropped"),
              now)) {
      return;
    }
    overload_waiting_ = false;
  }
  if (store_waiting_) {
    if (!send(Fault(tpp_firmware_v1_FaultKind_FAULT_KIND_STORE, "", "the store failed"),
              now)) {
      return;
    }
    store_waiting_ = false;
  }
  if (!publish_settings(now)) {
    return;
  }
  for (std::uint32_t pin = 0; pins_waiting_ != 0 && pin < 64u; ++pin) {
    const std::uint64_t bit = std::uint64_t{1} << pin;
    if ((pins_waiting_ & bit) == 0) {
      continue;
    }
    if (desk_.watched(static_cast<std::int32_t>(pin)) &&
        !send_pin(pin, (pins_high_ & bit) != 0, now)) {
      return;
    }
    pins_waiting_ &= ~bit;
  }
}

}  // namespace tpp::fw
