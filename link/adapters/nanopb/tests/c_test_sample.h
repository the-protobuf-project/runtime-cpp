// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/adapters/nanopb/tests/c_test_sample.h The Sample of c_test.c: one with
 * every field set (that of tests/vector.txtpb), a comparison field by field, and the hex
 * of bytes. @ingroup link_nanopb */
#ifndef TPP_LINK_ADAPTERS_NANOPB_TESTS_C_TEST_SAMPLE_H_
#define TPP_LINK_ADAPTERS_NANOPB_TESTS_C_TEST_SAMPLE_H_

#include <stdint.h>
#include <string.h>

#include "adapter_test.pb.h"

/** A Sample with every field set, the one of tests/vector.txtpb. */
static tpp_adapter_test_Sample vector_sample(void) {
    tpp_adapter_test_Sample m = tpp_adapter_test_Sample_init_zero;
    m.id = 300;
    m.stamp = -2;
    m.offset = -3;
    m.ratio = 1.5f;
    strcpy(m.name, "thermo");
    m.data.size = 3;
    m.data.bytes[0] = 1;
    m.data.bytes[1] = 2;
    m.data.bytes[2] = 0xff;
    m.values_count = 4;
    m.values[0] = 1;
    m.values[1] = 2;
    m.values[2] = 3;
    m.values[3] = -1;
    m.has_inner = true;
    m.inner.delta = -7;
    m.inner.on = true;
    m.items_count = 2;
    m.items[0].delta = 1;
    m.items[1].on = true;
    m.mode = tpp_adapter_test_Mode_MODE_SLOW;
    return m;
}

/** The hex of bytes. */
static void to_hex(const uint8_t *b, uint32_t n, char *out) {
    static const char digits[] = "0123456789abcdef";
    for (uint32_t i = 0; i < n; i++) {
        out[(size_t)2 * i] = digits[b[i] >> 4];
        out[2 * i + 1] = digits[b[i] & 15u];
    }
    out[(size_t)2 * n] = 0;
}

/** Two Samples are equal field by field. */
static int same_sample(const tpp_adapter_test_Sample *a,
                       const tpp_adapter_test_Sample *b) {
    return a->id == b->id && a->stamp == b->stamp && a->offset == b->offset &&
           a->ratio == b->ratio && strcmp(a->name, b->name) == 0 &&
           a->data.size == b->data.size &&
           memcmp(a->data.bytes, b->data.bytes, a->data.size) == 0 &&
           a->values_count == b->values_count &&
           memcmp(a->values, b->values, a->values_count * sizeof a->values[0]) == 0 &&
           a->has_inner == b->has_inner && a->inner.delta == b->inner.delta &&
           a->inner.on == b->inner.on && a->items_count == b->items_count &&
           a->items[0].delta == b->items[0].delta && a->items[1].on == b->items[1].on &&
           a->mode == b->mode;
}

#endif /* TPP_LINK_ADAPTERS_NANOPB_TESTS_C_TEST_SAMPLE_H_ */
