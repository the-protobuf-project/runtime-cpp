// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/host_args.c The command line of updates_onelink_host
 * (host_args.h): the options of host_main.c with their defaults, and the file of the
 * signed offer. @ingroup updates_onelink */
#include "host_args.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/** Loads a signed offer from path: a 4-byte key id (little-endian), the 108-byte body and
 * the 64-byte signature; @param path the file @param key the key id @param body the body
 * @param sig the signature @return 1 when all of it was read, else 0 */
int host_offer_load(const char *path, uint32_t *key, uint8_t body[108], uint8_t sig[64]) {
    uint8_t k[4] = {0};
    FILE *f = fopen(path, "rb");
    const int ok = f != NULL && fread(k, 1, 4, f) == 4 && fread(body, 1, 108, f) == 108 &&
                   fread(sig, 1, 64, f) == 64;
    if (f != NULL) {
        (void)fclose(f);
    }
    *key = (uint32_t)k[0] | ((uint32_t)k[1] << 8) | ((uint32_t)k[2] << 16) |
           ((uint32_t)k[3] << 24);
    return ok;
}

/** Reads the command line into a, with the defaults of the options that are not given.
 * @param argc the count of the words @param argv the words @param a the options @return
 * 0, or 2 for a bad command line (said on stderr) */
int host_args_parse(int argc, char **argv, host_args *a) {
    memset(a, 0, sizeof *a);
    a->attempt = 7u, a->timeout_s = 600u, a->in_trial = TPP_UPDATES_IN_TRIAL_CONFIRM,
    a->apply = 1u;
    for (int i = 1; i < argc; i++) {
        const char *k = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (strcmp(k, "--no-apply") == 0) {
            a->apply = 0u;
            continue;
        }
        if (v == NULL) {
            return fprintf(stderr,
                           "usage: %s --port N --device M --image FILE --manifest FILE "
                           "[--attempt N] [--in-trial confirm|revert|wait] [--no-apply] "
                           "[--chunk N] "
                           "[--timeout-s S] [--configure MS] [--replay COUNT]\n",
                           argv[0]),
                   2;
        }
        if ((strcmp(k, "--port") == 0 && number(v, &a->port, 65535u)) ||
            (strcmp(k, "--device") == 0 && number(v, &a->device, 65535u)) ||
            (strcmp(k, "--attempt") == 0 && number(v, &a->attempt, 1u << 30)) ||
            (strcmp(k, "--chunk") == 0 && number(v, &a->chunk, 240u)) ||
            (strcmp(k, "--timeout-s") == 0 && number(v, &a->timeout_s, 86400u)) ||
            (strcmp(k, "--configure") == 0 && number(v, &a->configure, 60000u)) ||
            (strcmp(k, "--replay") == 0 && number(v, &a->replay, 60u))) {
            i++;
        } else if (strcmp(k, "--image") == 0) {
            a->image = v, i++;
        } else if (strcmp(k, "--manifest") == 0) {
            a->manifest = v, i++;
        } else if (strcmp(k, "--in-trial") == 0) {
            a->in_trial = strcmp(v, "revert") == 0 ? TPP_UPDATES_IN_TRIAL_REVERT
                          : strcmp(v, "wait") == 0 ? TPP_UPDATES_IN_TRIAL_WAIT
                                                   : TPP_UPDATES_IN_TRIAL_CONFIRM,
            i++;
        } else {
            return fprintf(stderr, "unknown argument %s\n", k), 2;
        }
    }
    return 0;
}
