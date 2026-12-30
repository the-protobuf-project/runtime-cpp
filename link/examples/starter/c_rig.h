// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/c_rig.h The C device of device.h on one end of a wire in
   memory, for tests: one device, one link, no heap, and a clock that the test moves. It
   is the C counterpart of starter::Device in a test that drives both devices the same way
   (cpp/replay_rig.hpp); the host is another program on the other end of the wire.
   @ingroup link_examples */
#ifndef STARTER_C_RIG_H
#define STARTER_C_RIG_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Sets up the C device and starts it on end (0 or 1) of pair, a tpp_host_pair of
 * link/drivers/memory (void* so that this header names no wire); now is the clock.
 * TPP_LINK_OK or a code. */
int32_t c_rig_open(void* pair, uint32_t end, uint64_t now);

/** One turn of the loop of the device (device_turn) at time now. */
void c_rig_turn(uint64_t now);

/** The readings that the device has taken so far. */
uint32_t c_rig_readings(void);

/** How many replays the device noted as finished with OK (DEVICE_NOTE_REPLAY_FINISHED)
 * since c_rig_open. */
uint32_t c_rig_finished(void);

/** How many requests the link of the device answered with BUSY (the host sends them
 * again) since c_rig_open. */
uint32_t c_rig_busy(void);

/** Closes the link; the device is empty afterwards. Harmless twice. */
void c_rig_close(void);

#ifdef __cplusplus
}
#endif
#endif
