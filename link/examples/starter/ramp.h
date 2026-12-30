// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/ramp.h The temperature source of the computer: a
   deterministic ramp, so that a test knows every reading. The board build uses it too
   (the ESP32-S3 board code has no hook for the chip's temperature sensor). Write your own
   function of the type device_config.temperature to read a real sensor.
   @ingroup link_examples */
#ifndef STARTER_RAMP_H
#define STARTER_RAMP_H
#include <stdint.h>

/** The lowest value of the ramp, in hundredths of a degree Celsius (10.00 degrees). */
#define RAMP_BASE 1000
/** The number of values before the ramp starts again at RAMP_BASE: the top is 14999,
 * inside the proto's bound of 15000. */
#define RAMP_SPAN 14000u

/** The state of the ramp: how many readings it has given. Zero is the start state. */
typedef struct ramp {
    uint32_t n;
} ramp;

/** The next reading of the ramp, in hundredths of a degree: RAMP_BASE, then one more each
 * time, then RAMP_BASE again after RAMP_SPAN. user is a ramp. */
int32_t ramp_temperature(void *user);
#endif
