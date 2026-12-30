// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/host_args.h The command line of updates_onelink_host
 * (host_main.c): its options, read from the words of the command line, and the file of
 * the signed offer. @ingroup updates_onelink */
#ifndef TPP_UPDATES_ONELINK_HOST_ARGS_H_
#define TPP_UPDATES_ONELINK_HOST_ARGS_H_

#include <stdint.h>

#include "tpp/updates/run.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The options of the command line. */
typedef struct host_args {
    /** @{ */ uint32_t port, device, attempt, chunk, timeout_s, in_trial, apply,
        configure, replay;
    /**< --port, --device, --attempt (7), --chunk, --timeout-s (600), --in-trial
     * (confirm), 0 for --no-apply, --configure, --replay */ /** @} */
    const char *image;    /**< --image, the image file */
    const char *manifest; /**< --manifest, the file of the signed offer */
} host_args;

/** Reads the command line into a, with the defaults of the options that are not given.
 * @param argc the count of the words @param argv the words @param a the options @return
 * 0, or 2 for a bad command line (said on stderr) */
int host_args_parse(int argc, char **argv, host_args *a);
/** Loads a signed offer from path: a 4-byte key id (little-endian), the 108-byte body and
 * the 64-byte signature; @param path the file @param key the key id @param body the body
 * @param sig the signature @return 1 when all of it was read, else 0 */
int host_offer_load(const char *path, uint32_t *key, uint8_t body[108], uint8_t sig[64]);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_ONELINK_HOST_ARGS_H_ */
