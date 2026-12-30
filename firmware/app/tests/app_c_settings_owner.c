// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/app_c_settings_owner.c app_c_settings_owner.c: an owner's C
 * code over tpp/firmware/app/app.h only: it reads settings. It is compiled as C11.
 * @ingroup fw_app */
#include "app_c_settings_owner.h"

/* Reads all the settings again: the sum of limit and level while the flag is on, and the
 * sum of the bytes of the key. */
void reader_read(reader *r) {
    r->sum = tpp_fw_flag_setting_get(&r->on) ? tpp_fw_number_setting_get(&r->limit) +
                                                   tpp_fw_number_setting_get(&r->level)
                                             : 0;
    const tpp_fw_setting_bytes key = tpp_fw_bytes_setting_get(&r->key);
    r->key_sum = 0;
    for (uint32_t i = 0; i < key.size; ++i) {
        r->key_sum += key.bytes[i];
    }
}
