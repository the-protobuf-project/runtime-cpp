// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/device_args.c The command line of updates_onelink_device
 * (device_args.h): the options of device_main.c and their defaults.
 * @ingroup updates_onelink */
#include "device_args.h"

#include <stdlib.h>
#include <string.h>

#include "updates/examples/plat.h"

/** Parses w as a decimal number no greater than max into *out. @param w the word
 * @param out the number @param max the largest allowed @return 1 when it is one, else 0
 */
static int number(const char *w, uint32_t *out, uint32_t max) {
    char *end = NULL;
    const unsigned long v = strtoul(w, &end, 10);
    if (end == w || *end != '\0' || v > max) {
        return 0;
    }
    return *out = (uint32_t)v, 1;
}

/** Reads the command line into a; the options that are required must be there.
 * @param argc the count of the words @param argv the words @param a the options @return 1
 * when they are valid, 0 when an option is unknown, its value is not valid or a required
 * one is missing */
int device_args_parse(int argc, char **argv, device_args *a) {
    a->healthy_ms = 600000u, a->trial_ms = 1800000u, a->profile = FAKE_BOOT_ESP;
    for (int i = 1; i + 1 < argc; i += 2) {
        const char *k = argv[i], *v = argv[i + 1];
        if (strcmp(k, "--port") == 0               ? !number(v, &a->port, 65535u)
            : strcmp(k, "--peer") == 0             ? !number(v, &a->peer, 65535u)
            : strcmp(k, "--image-slot-size") == 0  ? !number(v, &a->slot, 1u << 22)
            : strcmp(k, "--seconds") == 0          ? !number(v, &a->seconds, 86400u)
            : strcmp(k, "--healthy-ms") == 0       ? !number(v, &a->healthy_ms, 1u << 30)
            : strcmp(k, "--trial-timeout-ms") == 0 ? !number(v, &a->trial_ms, 1u << 30)
                                                   : 0) {
            return 0;
        }
        if (strcmp(k, "--state") == 0) {
            a->state = v;
        } else if (strcmp(k, "--profile") == 0) {
            a->profile = strcmp(v, "mcuboot") == 0 ? FAKE_BOOT_MCUBOOT : FAKE_BOOT_ESP;
        } else if (strcmp(k, "--health") == 0) {
            a->health = strcmp(v, "failed") == 0;
        } else if (strcmp(k, "--replay-gate") == 0) {
            a->gate = strcmp(v, "update") == 0;
        }
    }
    return argc % 2 == 1 && a->port != 0u && a->peer != 0u && a->slot >= 4096u &&
           a->state != NULL;
}
