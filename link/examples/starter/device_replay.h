// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/device_replay.h What the two files of the device of the
   starter share: the steps of ReplayReadings (device_replay.c), which device_start
   serves, and the notes that both give. Not for the application: it uses device.h.
   @ingroup link_examples */
#ifndef STARTER_DEVICE_REPLAY_H
#define STARTER_DEVICE_REPLAY_H
#include <stdint.h>

#include "device.h"

/** The steps of ReplayReadings: start (a count of 1 to DEVICE_RING, one replay at a
 * time), failed, ended and ready (the host has room again). */
extern const thermo_link_replay_readings_steps device_replay_steps;

/** Gives a note of kind with a and b to the application, when it asked for notes.
 * @param d the device @param kind DEVICE_NOTE_* @param a what the kind says @param b what
 * the kind says */
void device_say(const device *d, uint32_t kind, int64_t a, int64_t b);

#endif
