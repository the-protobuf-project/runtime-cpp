// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/app_c_owner.c app_c_owner.c: an owner's C code over
 * tpp/firmware/app/app.h only. It is compiled as C11. @ingroup fw_app */
#include "app_c_owner.h"

/* Turns the LED over. */
static void on_alarm(void *user, uint64_t now_ms) {
    owner *o = user;
    o->alarms++;
    o->last_ms = now_ms;
    (void)tpp_fw_led_set(&o->led, !tpp_fw_led_is_on(&o->led));
}

/* Keeps the record. */
static void on_record(void *user, uint32_t what, uint32_t value) {
    owner *o = user;
    o->what = what;
    o->value = value;
}

/* Takes the records and starts the alarm that turns the LED over every period_ms; its id
 * goes to *id. The result of the runner. */
int32_t owner_start(owner *o, uint64_t period_ms, uint32_t *id) {
    int32_t rc = tpp_fw_runner_on_record(o->runner, on_record, o);
    return rc != TPP_LINK_OK ? rc
                             : tpp_fw_runner_every(o->runner, period_ms, on_alarm, o, id);
}
