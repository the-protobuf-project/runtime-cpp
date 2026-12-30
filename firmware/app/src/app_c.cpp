// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/src/app_c.cpp app_c.cpp: tpp/firmware/app/app.h over the C++
 * library. Each function checks its pointers and calls the library; no behaviour is added
 * here. @ingroup fw_app */
#include "tpp/firmware/app/app_c.hpp"

/// The functions of one kind of LED, called with the part.
struct tpp_fw_led_ops {
  int32_t (*set)(void* part, bool on);                  ///< Switches it.
  bool (*is_on)(const void* part);                      ///< Reads it back.
  int32_t (*status)(const void* part);                  ///< The last hw result.
  int32_t (*show)(void* part, tpp::fw::Colour colour);  ///< Shows a colour.
};

namespace tpp::fw {
namespace {

/// Shows a colour on an addressable LED. @param led the LED @param colour the colour
/// @return what RgbLed::show gives
int32_t Show(RgbLed& led, Colour colour) {
  return led.show(colour);
}
/// A plain LED has no colour. @return TPP_LINK_E_UNSUPPORTED
int32_t Show(Led&, Colour) {
  return TPP_LINK_E_UNSUPPORTED;
}

/// The functions of the LED class L (Led or RgbLed).
template <class L>
constexpr tpp_fw_led_ops kLedOps{
    [](void* part, bool on) -> int32_t { return static_cast<L*>(part)->set(on); },
    [](const void* part) { return static_cast<const L*>(part)->is_on(); },
    [](const void* part) -> int32_t { return static_cast<const L*>(part)->status(); },
    [](void* part, Colour colour) -> int32_t {
      return Show(*static_cast<L*>(part), colour);
    },
};

/// The runner behind a C handle. @param r the handle @return the runner
Runner* Of(tpp_fw_runner* r) {
  return reinterpret_cast<Runner*>(r);
}
/// The same for one that is only read. @param r the handle @return the runner
const Runner* Of(const tpp_fw_runner* r) {
  return reinterpret_cast<const Runner*>(r);
}

/// True when the handle was filled. @param led the handle @return true when it has its
/// functions and its part
bool Good(const tpp_fw_led* led) {
  return led != nullptr && led->ops != nullptr && led->part != nullptr;
}

/// Gives the id of a new alarm to the caller, or the code of why there is none.
/// @param made the alarm, or why there is none @param id receives the id; may be null
/// @return 0, or the code of the error
int32_t Give(const link::Result<AlarmId>& made, uint32_t* id) {
  if (made.ok() && id != nullptr) {
    *id = made.value();
  }
  return made.status().value();
}

static_assert(TPP_FW_LIFE_BOOT == static_cast<int>(Life::Boot) &&
                  TPP_FW_LIFE_CHECK == static_cast<int>(Life::Check) &&
                  TPP_FW_LIFE_LINK_WAIT == static_cast<int>(Life::LinkWait) &&
                  TPP_FW_LIFE_RUNNING == static_cast<int>(Life::Running) &&
                  TPP_FW_LIFE_LINK_LOST == static_cast<int>(Life::LinkLost) &&
                  TPP_FW_LIFE_SAFE == static_cast<int>(Life::Safe),
              "the C life states are the C++ ones");

}  // namespace

tpp_fw_led CHandle(Led& led) {
  return {&kLedOps<Led>, &led};
}
tpp_fw_led CHandle(RgbLed& led) {
  return {&kLedOps<RgbLed>, &led};
}
tpp_fw_runner* CHandle(Runner& runner) {
  return reinterpret_cast<tpp_fw_runner*>(&runner);
}

link::Rpc RpcOf(std::int32_t result) {
  return result >= 0 && result <= 16 ? static_cast<link::Rpc>(result)
                                     : link::Rpc::Internal;
}

}  // namespace tpp::fw

using tpp::fw::Of;

int32_t tpp_fw_led_set(const tpp_fw_led* led, bool on) {
  return tpp::fw::Good(led) ? led->ops->set(led->part, on) : TPP_LINK_E_INVALID_ARGUMENT;
}
int32_t tpp_fw_led_show(const tpp_fw_led* led, uint8_t red, uint8_t green, uint8_t blue) {
  return tpp::fw::Good(led) ? led->ops->show(led->part, {red, green, blue})
                            : TPP_LINK_E_INVALID_ARGUMENT;
}

bool tpp_fw_led_is_on(const tpp_fw_led* led) {
  return tpp::fw::Good(led) && led->ops->is_on(led->part);
}
int32_t tpp_fw_led_status(const tpp_fw_led* led) {
  return tpp::fw::Good(led) ? led->ops->status(led->part) : TPP_LINK_E_INVALID_ARGUMENT;
}

uint64_t tpp_fw_runner_now(const tpp_fw_runner* runner) {
  return runner != nullptr ? Of(runner)->now() : 0;
}
tpp_fw_life tpp_fw_runner_life(const tpp_fw_runner* runner) {
  return runner != nullptr ? static_cast<tpp_fw_life>(Of(runner)->life())
                           : TPP_FW_LIFE_BOOT;
}

int32_t tpp_fw_runner_once(tpp_fw_runner* runner, uint64_t when_ms, tpp_fw_alarm_fn fn,
                           void* user, uint32_t* id) {
  if (runner == nullptr || fn == nullptr) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  return tpp::fw::Give(
      Of(runner)->once(when_ms, [fn, user](std::uint64_t now) { fn(user, now); }), id);
}

int32_t tpp_fw_runner_every(tpp_fw_runner* runner, uint64_t period_ms, tpp_fw_alarm_fn fn,
                            void* user, uint32_t* id) {
  if (runner == nullptr || fn == nullptr) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  return tpp::fw::Give(
      Of(runner)->every(period_ms, [fn, user](std::uint64_t now) { fn(user, now); }), id);
}

int32_t tpp_fw_runner_cancel(tpp_fw_runner* runner, uint32_t id) {
  return runner != nullptr ? Of(runner)->cancel(id).value() : TPP_LINK_E_INVALID_ARGUMENT;
}

int32_t tpp_fw_runner_on_record(tpp_fw_runner* runner, tpp_fw_record_fn fn, void* user) {
  if (runner == nullptr) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  tpp::fw::Hook<const tpp::fw::Record&> hook;
  if (fn != nullptr) {
    hook = tpp::fw::Hook<const tpp::fw::Record&>(
        [fn, user](const tpp::fw::Record& r) { fn(user, r.what, r.value); });
  }
  Of(runner)->on_record(hook);
  return TPP_LINK_OK;
}

int32_t tpp_fw_runner_post(tpp_fw_runner* runner, uint32_t what, uint32_t value) {
  if (runner == nullptr || (what & tpp::fw::kLibraryRecord) != 0) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  return Of(runner)->post({what, value}).value();
}

int32_t tpp_fw_runner_post_from_isr(tpp_fw_runner* runner, uint32_t what,
                                    uint32_t value) {
  if (runner == nullptr || (what & tpp::fw::kLibraryRecord) != 0) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  return Of(runner)->post_from_isr({what, value}).value();
}

void tpp_fw_runner_feed(tpp_fw_runner* runner) {
  if (runner != nullptr) {
    Of(runner)->feed();
  }
}

int32_t tpp_fw_runner_restart(tpp_fw_runner* runner) {
  return runner != nullptr ? Of(runner)->restart(tpp_os_now_ms()).value()
                           : TPP_LINK_E_INVALID_ARGUMENT;
}
