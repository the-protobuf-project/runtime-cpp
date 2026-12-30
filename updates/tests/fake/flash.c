// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake/flash.c The fake flash; see flash.h. @ingroup updates_tests
 */
#include "updates/tests/fake/flash.h"

#include <stdlib.h>
#include <string.h>

#include "tpp/updates/codes.h"

/** Makes an erased fake flash on the heap (tests only); 0, or -1 for a bad geometry or no
 * memory. */
int fake_flash_init(fake_flash *f, uint32_t size, uint32_t erase_size,
                    uint32_t write_unit, fake_cut *cut) {
    memset(f, 0, sizeof *f);
    f->mem = (uint8_t *)malloc(size);
    f->dirty = (uint8_t *)calloc(size, 1u);
    if (f->mem == NULL || f->dirty == NULL || erase_size == 0u ||
        size % erase_size != 0u || write_unit == 0u || erase_size % write_unit != 0u) {
        return -1;
    }
    memset(f->mem, 0xFF, size);
    f->size = size;
    f->erase_size = erase_size;
    f->write_unit = write_unit;
    f->rng = 0x2545F491u;
    f->cut = cut;
    return 0;
}

/** Frees the flash and clears f. */
void fake_flash_free(fake_flash *f) {
    free(f->mem);
    free(f->dirty);
    memset(f, 0, sizeof *f);
}

/** The next byte of the flash's xorshift generator, for the bits a power cut leaves. */
static uint8_t next_random(fake_flash *f) {
    f->rng ^= f->rng << 13;
    f->rng ^= f->rng >> 17;
    f->rng ^= f->rng << 5;
    return (uint8_t)(f->rng >> 24);
}

/** Erases the unit at addr, torn or skipped when a cut says so; OK, INVALID_ARGUMENT for
 * a broken rule, or IO. */
int32_t fake_flash_erase(fake_flash *f, uint32_t addr) {
    uint32_t fate;
    if (addr % f->erase_size != 0u || addr >= f->size) {
        return f->violations++, TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    fate = fake_cut_op(f->cut, FAKE_OP_ERASE);
    if (fate == FAKE_SKIP) {
        return TPP_UPDATES_E_IO;
    }
    f->erases++;
    for (uint32_t i = 0u; i < f->erase_size; i++) {
        const int torn = fate == FAKE_TEAR && i >= f->erase_size / 2u;
        f->mem[addr + i] = torn ? next_random(f) : 0xFFu;
        f->dirty[addr + i] = torn ? 1u : 0u;
    }
    return fate == FAKE_TEAR ? TPP_UPDATES_E_IO : fake_cut_end(f->cut, TPP_UPDATES_OK);
}

/** Programs len bytes at addr, only clearing bits and each byte once; OK,
 * INVALID_ARGUMENT for a broken rule, or IO. */
int32_t fake_flash_program(fake_flash *f, uint32_t addr, const uint8_t *data,
                           uint32_t len) {
    uint32_t fate, n = len;
    if (len == 0u || addr % f->write_unit != 0u || len % f->write_unit != 0u ||
        addr > f->size || len > f->size - addr) {
        return f->violations++, TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    for (uint32_t i = 0u; i < len; i++) {
        if (f->dirty[addr + i] != 0u) {
            return f->violations++,
                   TPP_UPDATES_E_INVALID_ARGUMENT; /* a byte programmed twice without an
                                                      erase */
        }
        if ((data[i] & (uint8_t)~f->mem[addr + i]) != 0u) {
            return f->violations++,
                   TPP_UPDATES_E_INVALID_ARGUMENT; /* a program that sets a bit */
        }
    }
    fate = fake_cut_op(f->cut, FAKE_OP_PROGRAM);
    if (fate == FAKE_SKIP) {
        return TPP_UPDATES_E_IO;
    }
    if (fate == FAKE_TEAR) {
        n = f->cut->variant == 0u ? 1u : f->cut->variant == 1u ? len / 2u : len - 1u;
    }
    for (uint32_t i = 0u; i < n; i++) {
        f->mem[addr + i] = (uint8_t)(f->mem[addr + i] & data[i]);
        f->dirty[addr + i] = 1u;
    }
    f->programs++;
    return fate == FAKE_TEAR ? TPP_UPDATES_E_IO : fake_cut_end(f->cut, TPP_UPDATES_OK);
}

/** Copies len bytes at addr into out; OK, or INVALID_ARGUMENT outside the flash. */
int32_t fake_flash_read(const fake_flash *f, uint32_t addr, uint8_t *out, uint32_t len) {
    if (addr > f->size || len > f->size - addr) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memcpy(out, f->mem + addr, len);
    return TPP_UPDATES_OK;
}

/** 1 when every byte of [addr, addr + len) is 0xFF, else 0. */
int fake_flash_blank(const fake_flash *f, uint32_t addr, uint32_t len) {
    for (uint32_t i = 0u; i < len; i++) {
        if (f->mem[addr + i] != 0xFFu) {
            return 0;
        }
    }
    return 1;
}
