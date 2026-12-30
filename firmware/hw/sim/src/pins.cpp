// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/src/pins.cpp pins.cpp: the pins of the simulated chip:
 * tpp_hw_pin_setup, _write, _read and _watch over arrays of levels, a log of every
 * action, and the world's side. @ingroup fw_hw */
#include "state.hpp"

namespace tpp::fw::sim {

State g_state{};

std::int32_t refuse(std::int32_t code) {
  ++g_state.refused;
  return code;
}

void clear_pins(State& s) {
  for (std::uint32_t i = 0; i < kPins; ++i) {
    s.is_set[i] = s.has_outside[i] = s.rgb_set[i] = s.held[i] = false;
    s.rgb[i] = 0;
    s.mode[i] = s.drive[i] = s.outside[i] = 0;
    s.edge[i] = TPP_HW_EDGE_NONE;
    s.what[i] = 0;
    s.post[i] = nullptr;
    s.ctx[i] = nullptr;
  }
  s.count = s.refused = 0;
  clear_analog(false);
}

namespace {
/// Logs an action. @param pin the pin @param level the level @param mode the mode
/// @param kind what was done
void note(std::uint32_t pin, std::int32_t level, std::int32_t mode, Kind kind) {
  State& s = g_state;
  if (s.count < kLogSize) {
    s.log[s.count] = Action{pin, level, mode, kind};
  }
  ++s.count;
}
/// True for an input mode. @param mode the mode @return true for the three input modes
bool is_input(std::int32_t mode) {
  return mode == TPP_HW_PIN_INPUT || mode == TPP_HW_PIN_INPUT_PULL_UP ||
         mode == TPP_HW_PIN_INPUT_PULL_DOWN;
}
}  // namespace

std::int32_t level(std::uint32_t pin) {
  const State& s = g_state;
  if (pin < kPins && s.held[pin]) {
    return s.held_level[pin];
  }
  if (pin >= kPins || !s.is_set[pin]) {
    return pin < kPins && s.has_outside[pin] ? s.outside[pin] : 0;
  }
  if (!is_input(s.mode[pin])) {
    return s.drive[pin];
  }
  if (s.has_outside[pin]) {
    return s.outside[pin];
  }
  return s.mode[pin] == TPP_HW_PIN_INPUT_PULL_UP
             ? 1
             : 0;  // nothing drives it: the pull decides, a floating input reads low
}

std::int32_t mode(std::uint32_t pin) {
  return pin < kPins && g_state.is_set[pin] ? g_state.mode[pin] : kUnset;
}
bool is_output(std::uint32_t pin) {
  return pin < kPins && g_state.is_set[pin] && !is_input(g_state.mode[pin]);
}
bool watching(std::uint32_t pin) {
  return pin < kPins && g_state.edge[pin] != TPP_HW_EDGE_NONE;
}
std::size_t action_count() {
  return g_state.count;
}
Action action_at(std::size_t i) {
  return i < g_state.count && i < kLogSize ? g_state.log[i] : Action{};
}
std::size_t refusals() {
  return g_state.refused;
}

bool set_input(std::uint32_t pin, std::int32_t to) {
  State& s = g_state;
  if (pin >= kPins || (to != 0 && to != 1)) {
    return false;
  }
  if (s.is_set[pin] && !is_input(s.mode[pin])) {
    return true;  // an output ignores the world
  }
  const std::int32_t before = level(pin);
  s.has_outside[pin] = true;
  s.outside[pin] = to;
  const tpp_hw_edge e = s.edge[pin];
  const bool fires = e == TPP_HW_EDGE_BOTH || (e == TPP_HW_EDGE_RISING && to == 1) ||
                     (e == TPP_HW_EDGE_FALLING && to == 0);
  if (before != to && fires && s.post[pin] != nullptr) {
    (void)s.post[pin](s.ctx[pin], s.what[pin], static_cast<std::uint32_t>(to));
  }
  return true;
}

}  // namespace tpp::fw::sim

using namespace tpp::fw::sim;

extern "C" int32_t tpp_hw_pin_setup(uint32_t pin, tpp_hw_pin_mode mode,
                                    int32_t start_level) {
  State& s = g_state;
  if (pin >= kPins) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  switch (mode) {
    case TPP_HW_PIN_INPUT:
    case TPP_HW_PIN_INPUT_PULL_UP:
    case TPP_HW_PIN_INPUT_PULL_DOWN:
      break;
    case TPP_HW_PIN_OUTPUT:
      if (start_level != 0 && start_level != 1) {
        return refuse(TPP_LINK_E_INVALID_ARGUMENT);
      }
      break;
    case TPP_HW_PIN_OUTPUT_OPEN_DRAIN:
      return refuse(TPP_LINK_E_UNSUPPORTED);  // the simulated pads have no open drain
    default:
      return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  s.is_set[pin] = true;
  s.held[pin] = false;  // the new program drives the pad now
  s.mode[pin] = mode;
  s.drive[pin] = mode == TPP_HW_PIN_OUTPUT ? start_level : 0;
  s.edge[pin] = TPP_HW_EDGE_NONE;  // a new setup ends the watch of the old one
  note(pin, level(pin), mode, Kind::Setup);
  return TPP_LINK_OK;
}

extern "C" int32_t tpp_hw_pin_write(uint32_t pin, int32_t level) {
  State& s = g_state;
  if (pin >= kPins || (level != 0 && level != 1)) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  if (!s.is_set[pin] || s.mode[pin] != TPP_HW_PIN_OUTPUT) {
    return refuse(TPP_LINK_E_BAD_STATE);
  }
  s.drive[pin] = level;
  note(pin, level, s.mode[pin], Kind::Write);
  return TPP_LINK_OK;
}

extern "C" int32_t tpp_hw_pin_read(uint32_t pin, int32_t* level) {
  if (pin >= kPins || level == nullptr) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  *level = tpp::fw::sim::level(pin);
  return TPP_LINK_OK;
}

extern "C" int32_t tpp_hw_pin_watch(uint32_t pin, tpp_hw_edge edge, uint32_t what,
                                    tpp_hw_post_fn post, void* ctx) {
  State& s = g_state;
  if (pin >= kPins || edge < TPP_HW_EDGE_NONE || edge > TPP_HW_EDGE_BOTH ||
      (edge != TPP_HW_EDGE_NONE && post == nullptr)) {
    return refuse(TPP_LINK_E_INVALID_ARGUMENT);
  }
  if (!s.is_set[pin] || !is_input(s.mode[pin])) {
    return refuse(TPP_LINK_E_BAD_STATE);
  }
  s.edge[pin] = edge;
  s.what[pin] = what;
  s.post[pin] = edge == TPP_HW_EDGE_NONE ? nullptr : post;
  s.ctx[pin] = ctx;
  return TPP_LINK_OK;
}
