// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/adaptors/esp-idf/misc.c
 * The opening of the adaptor, the clock and the incremental SHA-256 (PSA Crypto). NOT RUN
 * (see tpp_updates_esp.h). The PSA names are from the headers of the mbedtls component of
 * ESP-IDF 6.1.0 (tf-psa-crypto/include/psa/crypto.h).
 * @ingroup updates_adaptors */
#include <string.h>

#include "esp_map.h"
#include "esp_timer.h"
#include "psa/crypto.h"
#include "tpp_updates_esp.h"

int32_t tpp_updates_esp_open(tpp_updates_esp *e, const char *nvs_namespace) {
    memset(e, 0, sizeof *e);
    e->target = esp_ota_get_next_update_partition(NULL);
    if (e->target == NULL) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    return nvs_open(nvs_namespace, NVS_READWRITE, &e->nvs) == ESP_OK ? TPP_UPDATES_OK
                                                                     : TPP_UPDATES_E_IO;
}

/** Clock: milliseconds since the chip started. @param u not used @return the milliseconds
 */
static uint64_t now_ms(void *u) {
    (void)u;
    return (uint64_t)esp_timer_get_time() / 1000u;
}

void tpp_updates_esp_clock(tpp_updates_clock_ops *out) {
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out, out->abi_version = TPP_UPDATES_ABI_VERSION,
    out->now_ms = now_ms;
}

/** SHA-256: the size of the hash context, a PSA hash operation. @param u not used @return
 * the bytes */
static uint32_t ctx_size(void *u) {
    (void)u;
    return (uint32_t)sizeof(psa_hash_operation_t); /* the core refuses a context above
                                                      TPP_UPDATES_SHA256_CTX_MAX: sizeof
                                                      must be checked on the target */
}

/** SHA-256: starts a hash in ctx. @param u not used @param ctx the context @return OK, or
 * IO */
static int32_t start(void *u, void *ctx) {
    (void)u;
    *(psa_hash_operation_t *)ctx = psa_hash_operation_init();
    return psa_hash_setup((psa_hash_operation_t *)ctx, PSA_ALG_SHA_256) == PSA_SUCCESS
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_IO;
}

/** SHA-256: adds len bytes to the hash. @param u not used @param ctx the context
 * @param data the bytes @param len how many @return OK, or IO */
static int32_t update(void *u, void *ctx, const uint8_t *data, uint32_t len) {
    (void)u;
    return psa_hash_update((psa_hash_operation_t *)ctx, data, len) == PSA_SUCCESS
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_IO;
}

/** SHA-256: the 32-byte digest. @param u not used @param ctx the context @param out the
 * digest @return OK, or IO */
static int32_t finish(void *u, void *ctx, uint8_t out[32]) {
    size_t n = 0u;
    (void)u;
    return psa_hash_finish((psa_hash_operation_t *)ctx, out, 32u, &n) == PSA_SUCCESS &&
                   n == 32u
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_IO;
}

void tpp_updates_esp_sha256(tpp_updates_crypto_ops *out) {
    out->struct_size = (uint32_t)sizeof *out, out->abi_version = TPP_UPDATES_ABI_VERSION;
    out->sha256_ctx_size = ctx_size, out->sha256_start = start,
    out->sha256_update = update, out->sha256_finish = finish;
}
