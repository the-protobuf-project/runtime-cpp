// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/app_c_parts_owner.c app_c_parts_owner.c: an owner's C code
 * over tpp/firmware/app/app.h only: a button, a knob and a light. It is compiled as C11.
 * @ingroup fw_app */
#include "app_c_parts_owner.h"

/* The brightness that the knob asks for, or a negative code in *rc. */
static uint32_t wanted(const lamp *l, int32_t *rc) {
    uint32_t mv = 0;
    *rc = tpp_fw_analog_read(&l->knob, &mv);
    return mv >= LAMP_FULL_MV ? TPP_FW_DIMMER_FULL
                              : mv * TPP_FW_DIMMER_FULL / LAMP_FULL_MV;
}

/* The button went down or came up: the light follows the knob while it is held, and goes
 * to its safe value after. */
void lamp_button(lamp *l, bool down) {
    l->last = TPP_LINK_OK;
    if (!down) {
        l->releases++;
        l->last = tpp_fw_dimmer_set(&l->light, tpp_fw_dimmer_safe_value(&l->light));
        return;
    }
    l->presses++;
    const uint32_t value = wanted(l, &l->last);
    if (l->last == TPP_LINK_OK) {
        l->last = tpp_fw_dimmer_set(&l->light, value);
    }
}
