// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/include/tpp/hw_sim.hpp hw_sim.hpp: the simulated chip behind
 * tpp/hw.h, for tests on a computer: pins with their levels and a log of every action, a
 * reset reason and a retained block that the test sets, a watchdog that the test can let
 * expire, and a restart that the test sees. The functions of tpp/hw.h are defined in
 * hw/sim; this header is how a test looks at the chip and acts as the world around it. No
 * heap, no clock (time belongs to the test), one chip per program, no thread safety
 * except that set_input may run on another thread than the code under test only when the
 * test says so. @ingroup fw_hw */
#ifndef TPP_HW_SIM_HPP_
#define TPP_HW_SIM_HPP_

#include <cstddef>
#include <cstdint>

#include "tpp/hw.h"

namespace tpp::fw::sim {

/// Pins the simulated chip has: 0 to 63, so that the wiring of any board fits. Any other
/// pin is refused.
inline constexpr std::uint32_t kPins = 64;
/// Actions the log holds; later ones are counted but not kept.
inline constexpr std::size_t kLogSize = 128;
/// The mode of a pin that was not set up since the chip started.
inline constexpr std::int32_t kUnset = -1;

/// What an action of the log was.
enum class Kind : std::uint8_t {
  Setup,  ///< tpp_hw_pin_setup: the pin was made an input or an output.
  Write,  ///< tpp_hw_pin_write: an output was driven.
  Rgb,    ///< tpp_hw_rgb_write: a colour was sent; Action::level holds it as 0xRRGGBB.
  /// tpp_hw_pwm_setup or _write (tpp/hw_sim_analog.hpp): Action::level is the duty in
  /// parts per thousand; Action::mode is the frequency of a setup, 0 for a write.
  Pwm,
};

/// One action on a pin, as it was accepted.
struct Action {
  std::uint32_t pin = 0;  ///< The pin.
  /// The level an output was given; the level an input had when it was set up.
  std::int32_t level = 0;
  std::int32_t mode = 0;    ///< For a setup, the tpp_hw_pin_mode.
  Kind kind = Kind::Setup;  ///< Setup or write.
};

/// A new chip: no pin set up, an empty log, the reset reason POWER_ON, no restart asked,
/// the watchdog off, a zero retained block of kRetainedSimSize bytes.
void reset();
/// The power goes and comes back: pins are at their reset state, the log is empty, the
/// reason is POWER_ON, the watchdog is off, and the retained block holds garbage.
void power_loss();
/// The chip starts again with its power on: pins are at their reset state, the log is
/// empty, the retained block is kept, the reason is the one that the last restart, crash
/// or watchdog expiry gave (SOFTWARE when nothing did), and the watchdog is off.
void warm_restart();
/// Says whether the pads keep driving over a warm_restart (default false: they go back to
/// their reset state). When true, a pin that was an output shows its last level until the
/// new program sets it up, as on a chip whose panic restarts the processor and not the
/// pins. The new program finds the pin not set up (mode is kUnset). @param on true when
/// the pads keep driving
void pads_survive(bool on);
/// A panic: the next warm_restart has the reason CRASH.
void crash();
/// Sets the reason of the next start, and of the current one too (what
/// tpp_hw_reset_reason answers now). @param reason the reset reason
void set_reset_reason(tpp_hw_reset reason);

/// The mode pin was set up in (a tpp_hw_pin_mode), or kUnset. @param pin the pin number
/// @return the mode pin was set up in (a tpp_hw_pin_mode), or kUnset
std::int32_t mode(std::uint32_t pin);
/// True when pin is an output. @param pin the pin number @return true when pin is an
/// output
bool is_output(std::uint32_t pin);
/// The level of pin now, as tpp_hw_pin_read would say it (0 for a pin outside the chip).
/// @param pin the pin number @return the level of pin now, as tpp_hw_pin_read would say
/// it (0 for a pin outside the chip)
std::int32_t level(std::uint32_t pin);
/// The world drives an input to level (0 or 1) from outside: a button is pressed. A watch
/// on the pin with a matching edge calls its post function, as the interrupt would. An
/// output ignores it. False for a pin outside the chip. @param pin the pin number
/// @param level the level, 0 or 1 @return false for a pin outside the chip
bool set_input(std::uint32_t pin, std::int32_t level);
/// True while a watch is set on pin. @param pin the pin number @return true while a watch
/// is set on pin
bool watching(std::uint32_t pin);
/// The last colour written to pin with tpp_hw_rgb_write, as 0xRRGGBB (0 when none was).
/// @param pin the pin number @return the last colour written to pin with
/// tpp_hw_rgb_write, as 0xRRGGBB (0 when none was)
std::uint32_t rgb(std::uint32_t pin);
/// True when a colour was written to pin since the chip started. @param pin the pin
/// number @return true when a colour was written to pin since the chip started
bool rgb_written(std::uint32_t pin);
/// How many actions were logged since the chip started (also those past kLogSize).
/// @return how many actions were logged since the chip started (also those past kLogSize)
std::size_t action_count();
/// The i-th logged action; a zero Action for an i past the log. @param i the index
/// @return the i-th logged action
Action action_at(std::size_t i);
/// How many hw functions were refused since the chip started. @return how many hw
/// functions were refused since the chip started
std::size_t refusals();

/// How many times the code asked for a restart (tpp_hw_restart) since the simulator was
/// reset; the chip does not restart by itself. @return how many times the code asked for
/// a restart (tpp_hw_restart) since the simulator was reset
std::uint32_t restart_requests();
/// True while the watchdog is armed. @return true while the watchdog is armed
bool watchdog_armed();
/// The time the watchdog was armed with (0 when it is not armed). @return the time the
/// watchdog was armed with (0 when it is not armed)
std::uint32_t watchdog_ms();
/// How many times the watchdog was fed since it was last armed. @return how many times
/// the watchdog was fed since it was last armed
std::uint32_t watchdog_feeds();
/// The time passes with no feed: when the watchdog is armed it expires, which asks for a
/// restart with the reason WATCHDOG and disarms it. True when it expired. @return true
/// when it expired
bool watchdog_expire();
/// Says whether the watchdog can be stopped (default true). When false,
/// tpp_hw_watchdog_start(0) answers UNSUPPORTED, as some frameworks do. @param can false
/// when the watchdog cannot be stopped
void watchdog_can_stop(bool can);

/// Bytes the retained block of the simulated chip has: the most that hw.h allows, as on
/// the ESP32-S3 by default.
inline constexpr std::uint32_t kRetainedSimSize = TPP_HW_RETAINED_MAX;
/// The retained block itself, kRetainedSimSize bytes, for a test to read or to damage.
/// @return the retained block, kRetainedSimSize bytes
unsigned char* retained();
/// Says how many bytes tpp_hw_retained gives (0: the chip has none and the function
/// answers UNSUPPORTED); at most kRetainedSimSize. @param size the bytes, 0 to
/// kRetainedSimSize
void set_retained_size(std::uint32_t size);

}  // namespace tpp::fw::sim

#endif  // TPP_HW_SIM_HPP_
