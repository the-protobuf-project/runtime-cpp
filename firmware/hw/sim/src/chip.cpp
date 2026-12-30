// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/src/chip.cpp chip.cpp: the rest of the simulated chip: reset
 * reason, restart, watchdog, retained block, and the functions a test uses to start the
 * chip again. @ingroup fw_hw */
#include <cstring>

#include "state.hpp"
#include "tpp/hw_sim_store.hpp"

namespace tpp::fw::sim {

namespace {

/// Everything of a new chip but the store, which is flash.
void reset_chip() {
  State& s = g_state;
  clear_pins(s);
  for (std::uint32_t i = 0; i < kPins; ++i) {
    s.has_outside[i] = false;
  }
  clear_analog(true);
  s.reason = TPP_HW_RESET_POWER_ON;
  s.pending = TPP_HW_RESET_SOFTWARE;
  s.restarts = 0;
  s.pads_survive = false;
  s.wd_armed = false;
  s.wd_can_stop = true;
  s.wd_ms = s.wd_feeds = 0;
  std::memset(s.retained, 0, sizeof s.retained);
  s.retained_size = kRetainedSimSize;
}

}  // namespace

void reset() {
  reset_chip();
  store_clear();
}

void power_loss() {
  State& s = g_state;
  const bool can_stop = s.wd_can_stop;
  const std::uint32_t size = s.retained_size;
  const std::uint32_t restarts = s.restarts;
  const bool survive = s.pads_survive;
  reset_chip();
  store_power_on();
  s.wd_can_stop = can_stop;
  s.retained_size = size;
  s.restarts = restarts;
  s.pads_survive = survive;
  std::memset(s.retained, 0xA5, sizeof s.retained);  // what RAM holds after the power was
                                                     // off: nothing that passes a check
}

void warm_restart() {
  State& s = g_state;
  bool held[kPins];
  std::int32_t was[kPins];
  for (std::uint32_t i = 0; i < kPins; ++i) {
    held[i] = s.pads_survive && (s.held[i] || is_output(i));
    was[i] = level(i);
  }
  clear_pins(s);
  for (std::uint32_t i = 0; i < kPins; ++i) {
    s.held[i] = held[i];
    s.held_level[i] = was[i];
  }
  s.reason = s.pending;
  s.pending = TPP_HW_RESET_SOFTWARE;
  s.wd_armed = false;
  s.wd_ms = s.wd_feeds = 0;
  store_power_on();
}

void pads_survive(bool on) {
  g_state.pads_survive = on;
}
void crash() {
  g_state.pending = TPP_HW_RESET_CRASH;
}

void set_reset_reason(tpp_hw_reset reason) {
  g_state.reason = reason;
  g_state.pending = reason;
}

std::uint32_t restart_requests() {
  return g_state.restarts;
}
bool watchdog_armed() {
  return g_state.wd_armed;
}
std::uint32_t watchdog_ms() {
  return g_state.wd_armed ? g_state.wd_ms : 0;
}
std::uint32_t watchdog_feeds() {
  return g_state.wd_feeds;
}
void watchdog_can_stop(bool can) {
  g_state.wd_can_stop = can;
}

bool watchdog_expire() {
  State& s = g_state;
  if (!s.wd_armed) {
    return false;
  }
  s.wd_armed = false;
  s.pending = TPP_HW_RESET_WATCHDOG;
  ++s.restarts;
  return true;
}

unsigned char* retained() {
  return g_state.retained;
}
void set_retained_size(std::uint32_t size) {
  g_state.retained_size = size < kRetainedSimSize ? size : kRetainedSimSize;
}

}  // namespace tpp::fw::sim

using namespace tpp::fw::sim;

extern "C" int32_t tpp_hw_restart(void) {
  ++g_state.restarts;
  g_state.pending = TPP_HW_RESET_SOFTWARE;
  return TPP_LINK_OK;  // only the simulated chip returns: a real one is gone
}

extern "C" int32_t tpp_hw_reset_reason(tpp_hw_reset* reason) {
  if (reason == nullptr) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  *reason = g_state.reason;
  return TPP_LINK_OK;
}

extern "C" int32_t tpp_hw_watchdog_start(uint32_t timeout_ms) {
  State& s = g_state;
  if (timeout_ms == 0) {
    if (!s.wd_can_stop) {
      return refuse(TPP_LINK_E_UNSUPPORTED);
    }
    s.wd_armed = false;
    return TPP_LINK_OK;
  }
  s.wd_armed = true;
  s.wd_ms = timeout_ms;
  s.wd_feeds = 0;
  return TPP_LINK_OK;
}

extern "C" int32_t tpp_hw_watchdog_feed(void) {
  if (!g_state.wd_armed) {
    return refuse(TPP_LINK_E_BAD_STATE);
  }
  ++g_state.wd_feeds;
  return TPP_LINK_OK;
}

extern "C" int32_t tpp_hw_retained(void** block, uint32_t* size) {
  if (block == nullptr || size == nullptr) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  if (g_state.retained_size == 0) {
    return TPP_LINK_E_UNSUPPORTED;
  }
  *block = g_state.retained;
  *size = g_state.retained_size;
  return TPP_LINK_OK;
}
