// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/app_c_remembered_owner.c app_c_remembered_owner.c: an owner's
 * C code over tpp/firmware/settings/remembered.h only. It is compiled as C11.
 * @ingroup fw_app */
#include "app_c_remembered_owner.h"

/* Remembers the speed and the label; 0, or the first error. */
int32_t keeper_keep(const keeper *k, int32_t speed, const char *label) {
    const int32_t rc = tpp_fw_remembered_keep(&k->speed, &speed, sizeof speed);
    return rc != 0 ? rc : tpp_fw_remembered_keep_text(&k->label, label);
}

/* The speed that is remembered, or -1. */
int32_t keeper_speed(const keeper *k) {
    int32_t speed = -1;
    (void)tpp_fw_remembered_get(&k->speed, &speed, sizeof speed);
    return speed;
}
