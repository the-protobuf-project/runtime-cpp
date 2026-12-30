// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/include/tpp/hw_sim_store.hpp hw_sim_store.hpp: how a test looks
 * at the simulated store behind tpp/hw_store.h and breaks it: the power can go at any
 * single flash step, a value can be damaged, and the whole store can refuse. The store is
 * flash: it keeps its values over sim::warm_restart and sim::power_loss, and sim::reset
 * (a new chip) empties it. @ingroup fw_hw */
#ifndef TPP_HW_SIM_STORE_HPP_
#define TPP_HW_SIM_STORE_HPP_

#include <cstddef>
#include <cstdint>

#include "tpp/hw_store.h"

namespace tpp::fw::sim {

/// Values the simulated store can hold (as few as the smallest real one of the design);
/// an application has TPP_HW_STORE_LIBRARY_VALUES fewer.
inline constexpr std::size_t kStoreValues = 8;

/// Empties the store and ends every fault below; sim::reset does it too.
void store_clear();
/// The power goes after this many more flash steps (0: at the next one). The call in
/// progress and every later one answer IO, until sim::power_loss or sim::warm_restart
/// starts the chip again; what the flash held at that step stays. @param steps the flash
/// steps before the power goes
void store_cut_after(std::uint32_t steps);
/// True when the power went in the store and the chip was not started again. @return true
/// when the power went in the store and the chip was not started again
bool store_cut();
/// The chip starts again: the store works (its content stays). sim::power_loss and
/// sim::warm_restart call it.
void store_power_on();
/// How many flash steps were done since store_clear: writing a value of up to 240 bytes
/// takes many, so a test can cut at each of them. @return how many flash steps were done
/// since store_clear
std::uint32_t store_steps();
/// False: the store takes the values of an application until it is full, as a firmware
/// did that kept no room for the library's own. sim::reset makes it true again. @param on
/// false for a store that keeps no room for the library
void store_keep_room(bool on);
/// Every function of the store answers this code (0: it works again). @param code the
/// code every function answers, 0 for none
void store_refuse(std::int32_t code);
/// Some calls of the store fail with IO, times of them, after this many more calls (0:
/// from the next one on). With done true they do their work before, so the flash has the
/// new state and the caller does not know it. UINT32_MAX: none fails. @param calls the
/// calls before the first failure @param done true when the failing calls do their work
/// first @param times how many calls fail
void store_fail_call(std::uint32_t calls, bool done, std::uint32_t times = 1);
/// True when the first call of store_fail_call came. @return true when the first call of
/// store_fail_call came
bool store_call_failed();
/// Flips every bit of byte at of the value of key; false when there is no such byte.
/// @param key the key @param at the byte of its value @return false when there is no such
/// byte
bool store_damage(std::uint32_t key, std::size_t at);
/// True when key has a value. @param key the key @return true when key has a value
bool store_has(std::uint32_t key);

}  // namespace tpp::fw::sim

#endif  // TPP_HW_SIM_STORE_HPP_
