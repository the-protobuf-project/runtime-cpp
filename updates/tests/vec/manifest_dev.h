// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/vec/manifest_dev.h The device of the manifest vectors
 * (manifest_run.c): its facts and the signature algorithms it takes, set from the
 * key=value words of a line. Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_VEC_MANIFEST_DEV_H_
#define TPP_UPDATES_TESTS_VEC_MANIFEST_DEV_H_

#include <stdint.h>

#include "tpp/updates/manifest.h"
#include "updates/tests/vec/vec.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The facts of the device of a vector line, and the signature algorithms it takes. */
typedef struct manifest_dev {
    tpp_updates_offer_facts f; /**< the facts that the checks of an offer read */
    uint32_t algs;             /**< the signature algorithms it takes, one bit for each */
} manifest_dev;

/** Applies the key=value words from..to of a line to d, except the keys of the case
 * itself (skip lists them, comma separated); 0, or -1 for an unknown key or a bad value.
 */
int manifest_dev_apply(manifest_dev *d, const vec_line *l, int from, int to,
                       const char *skip);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_VEC_MANIFEST_DEV_H_ */
