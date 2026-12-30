// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/hw/sim/src/state.hpp state.hpp: the state of the simulated chip, shared by hw/sim/src/pins.cpp and hw/sim/src/chip.cpp. Private to the simulator: a test uses tpp/hw_sim.hpp. @ingroup fw_hw */
#ifndef TPP_HW_SIM_STATE_HPP_
#define TPP_HW_SIM_STATE_HPP_

#include <cstddef>
#include <cstdint>

#include "tpp/hw_sim.hpp"

namespace tpp::fw::sim {

/// Everything the simulated chip holds, constant-initialised: no constructor runs at start.
struct State {
  bool is_set[kPins] = {};                                   ///< The pin was set up since the chip started.
  std::int32_t mode[kPins] = {};                             ///< The mode of a pin that is set up.
  std::int32_t drive[kPins] = {};                            ///< The level an output drives.
  bool has_outside[kPins] = {};                              ///< The world drives the pin.
  std::int32_t outside[kPins] = {};                          ///< The level the world drives it to.
  tpp_hw_edge edge[kPins] = {};                              ///< The watch of each pin.
  std::uint32_t what[kPins] = {};                            ///< What a watch posts.
  tpp_hw_post_fn post[kPins] = {};                           ///< What a watch calls.
  void* ctx[kPins] = {};                                     ///< Its argument.
  bool held[kPins] = {};                                     ///< The pad still drives what the program before the restart drove.
  std::int32_t held_level[kPins] = {};                       ///< The level it drives.
  bool pads_survive = false;                                 ///< Pads keep driving over a warm restart.
  bool rgb_set[kPins] = {};                                  ///< An RGB colour was written to the pin since the chip started.
  std::uint32_t rgb[kPins] = {};                             ///< The last colour of the pin, 0xRRGGBB.
  Action log[kLogSize] = {};                                 ///< The first kLogSize actions.
  std::size_t count = 0;                                     ///< All actions.
  std::size_t refused = 0;                                   ///< Refused functions.
  tpp_hw_reset reason = TPP_HW_RESET_POWER_ON;               ///< Why the chip started this time.
  tpp_hw_reset pending = TPP_HW_RESET_SOFTWARE;              ///< Why it will start next time.
  std::uint32_t restarts = 0;                                ///< Asks for a restart.
  bool wd_armed = false;                                     ///< The watchdog is armed.
  bool wd_can_stop = true;                                   ///< It can be stopped.
  std::uint32_t wd_ms = 0;                                   ///< Its time.
  std::uint32_t wd_feeds = 0;                                ///< Feeds since it was armed.
  alignas(8) unsigned char retained[kRetainedSimSize] = {};  ///< The retained block.
  std::uint32_t retained_size = kRetainedSimSize;            ///< What tpp_hw_retained gives.
};

/// The one chip.
extern State g_state;
/// Puts every pin back to its reset state (no mode, low, nothing watched) and empties the log; the world's levels stay. @param s the chip
void clear_pins(State& s);
/// Puts the PWM pins back to nothing; with world, the voltages and the count of conversions go too (hw/sim/src/analog.cpp). @param world the voltages and the count go too
void clear_analog(bool world);
/// Counts a refusal and gives its code. @param code the code @return code
std::int32_t refuse(std::int32_t code);

}  // namespace tpp::fw::sim

#endif  // TPP_HW_SIM_STATE_HPP_
