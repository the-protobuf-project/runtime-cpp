// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/vec/manifest_dev.c The device of the manifest vectors
 * (manifest_dev.h): the keys of a "device" line, and of an offer line, read into the
 * facts of the device. @ingroup updates_tests */
#include "updates/tests/vec/manifest_dev.h"

#include <string.h>

/* Sets one key of a "device" line; 0, or -1 for an unknown key or a bad value. */
static int dev_set(manifest_dev *d, const char *k, const char *v) {
    tpp_updates_offer_facts *f = &d->f;
    uint32_t n = 0u;
    if (strcmp(k, "product") == 0) {
        return vec_hex(v, f->product_id, 16) == 16 ? 0 : -1;
    }
    if (strcmp(k, "audience") == 0) {
        return vec_hex(v, f->audience_id, 16) == 16 ? 0 : -1;
    }
    if (strcmp(k, "running") == 0) {
        return vec_version(v, &f->running);
    }
    if (strcmp(k, "last_version") == 0) {
        return strcmp(v, "-") == 0 ? 0 : vec_version(v, &f->last_version);
    }
    if (strcmp(k, "last_digest") == 0) {
        f->has_last = strcmp(v, "-") != 0;
        return f->has_last ? (vec_hex(v, f->last_digest, 32) == 32 ? 0 : -1) : 0;
    }
    if (strcmp(k, "algs") == 0) {
        d->algs = 0u;
        for (const char *p = v; *p != '\0'; p++) {
            if (*p >= '0' && *p <= '9') {
                d->algs |= 1u << (*p - '0');
            }
        }
        return 0;
    }
    if (strcmp(k, "attempt") == 0) {
        f->attempt_active = strcmp(v, "active") == 0;
        return f->attempt_active || strcmp(v, "none") == 0 ? 0 : -1;
    }
    if (strcmp(k, "precheck") == 0) {
        f->gate = strcmp(v, "BUSY") == 0 ? 1u : strcmp(v, "BATTERY_LOW") == 0 ? 2u : 0u;
        return f->gate != 0u || strcmp(v, "OK") == 0 ? 0 : -1;
    }
    if (vec_u32(v, &n) != 0) {
        return -1;
    }
    if (strcmp(k, "hw_rev") == 0) {
        f->hw_rev = n;
    } else if (strcmp(k, "slot_capacity") == 0) {
        f->slot_capacity = n;
    } else if (strcmp(k, "floor") == 0) {
        f->security_floor = n;
    } else if (strcmp(k, "trial") == 0) {
        f->trial_capable = (uint8_t)n;
    } else if (strcmp(k, "confirmed") == 0) {
        f->confirmed = (uint8_t)n;
    } else if (strcmp(k, "failures") == 0) {
        f->failures = n;
    } else {
        return -1;
    }
    return 0;
}

/** Applies the key=value words from..to of a line to d, except the keys of the case
 * itself (skip lists them, comma separated). */
int manifest_dev_apply(manifest_dev *d, const vec_line *l, int from, int to,
                       const char *skip) {
    for (int i = from; i < to; i++) {
        char key[40];
        const char *eq = strchr(l->w[i], '=');
        if (eq == NULL || (size_t)(eq - l->w[i]) >= sizeof key) {
            return -1;
        }
        memcpy(key, l->w[i], (size_t)(eq - l->w[i]));
        key[eq - l->w[i]] = '\0';
        if (strstr(skip, key) != NULL) {
            continue;
        }
        if (dev_set(d, key, eq + 1) != 0) {
            return -1;
        }
    }
    return 0;
}
