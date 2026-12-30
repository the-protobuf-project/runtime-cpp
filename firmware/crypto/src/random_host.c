// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/crypto/src/random_host.c
 * The random bytes of a computer: the operating system's generator (getentropy), for the
 * private keys and for the blinding inside Mbed TLS.
 * @ingroup fw_crypto */
#include <sys/random.h>
#include <unistd.h>

#include "psa/crypto.h"
#include "random.h"

int32_t tpp_fw_random(uint8_t *out, size_t len) {
    size_t done = 0;
    while (done < len) {
        const size_t part = len - done < 256u
                                ? len - done
                                : 256u; /* the most that getentropy gives at once */
        if (getentropy(&out[done], part) != 0) {
            return -1;
        }
        done += part;
    }
    return 0;
}

/** What Mbed TLS asks for random bytes when it is built with
 * MBEDTLS_PSA_CRYPTO_EXTERNAL_RNG (host_config.h). @param context not used
 * @param output where the bytes go @param output_size how many @param output_length where
 * how many were given is put @return PSA_SUCCESS or PSA_ERROR_INSUFFICIENT_ENTROPY */
psa_status_t mbedtls_psa_external_get_random(
    mbedtls_psa_external_random_context_t *context, uint8_t *output, size_t output_size,
    size_t *output_length) {
    (void)context;
    *output_length = 0;
    if (tpp_fw_random(output, output_size) != 0) {
        return PSA_ERROR_INSUFFICIENT_ENTROPY;
    }
    *output_length = output_size;
    return PSA_SUCCESS;
}
