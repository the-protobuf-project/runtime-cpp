// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/ramp.c The ramp of ramp.h. @ingroup link_examples */
#include "ramp.h"

/** The next reading of the ramp, in hundredths of a degree: RAMP_BASE and one more each
 * time, round after RAMP_SPAN. */
int32_t ramp_temperature(void *user) {
    ramp *r = (ramp *)user;
    int32_t value = RAMP_BASE + (int32_t)(r->n % RAMP_SPAN);
    r->n++;
    return value;
}
