// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/journal_test.c The cell tests of tests.md section 7 for the
 * record: every byte flipped, a cell cut at every length, a later layout and an unknown
 * state, the CRC check value. @ingroup updates_tests */
#include <string.h>

#include "tpp/updates/journal.h"
#include "updates/tests/check.h"

/** A record with sequence number seq and every field set. */
static tpp_updates_record sample(uint32_t seq) {
    tpp_updates_record r;
    memset(&r, 0, sizeof r);
    r.seq = seq;
    r.attempt_id = 0x12345678u;
    r.layout = TPP_UPDATES_RECORD_LAYOUT;
    r.state = TPP_UPDATES_STATE_DOWNLOADING;
    r.slot = 1u;
    r.offset = 8192u;
    r.size = 70000u;
    memset(r.image_digest, 0x5C, 32);
    r.to_version.major = 1u, r.to_version.minor = 3u;
    r.security_version = 6u;
    r.security_floor = 5u;
    return r;
}

/** A store of two journal cells. */
typedef struct two {
    uint8_t c[2][96];
} two;

/** Reads cell i of a store of two cells. */
static int32_t read_two(void *ctx, uint32_t i, uint8_t cell[96]) {
    if (i >= 2u) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    memcpy(cell, ((const two *)ctx)->c[i], 96);
    return TPP_UPDATES_OK;
}

/* A damaged newest cell in front of a good older one: the older one is current. */
static void previous_is_current(const uint8_t *bad) {
    two t;
    tpp_updates_record out, prev = sample(41u);
    uint32_t at = 9u;
    memcpy(t.c[0], bad, 96);
    tpp_updates_record_encode(&prev, t.c[1]);
    CHECK(tpp_updates_log_newest(read_two, &t, 2u, &out, &at) == TPP_UPDATES_OK);
    CHECK(out.seq == 41u && at == 1u);
}

/** A record with any one byte flipped is never read as valid. */
static void every_byte_flipped(void) {
    tpp_updates_record r = sample(42u), got;
    uint8_t good[96], cell[96];
    tpp_updates_record_encode(&r, good);
    CHECK(tpp_updates_record_decode(good, &got) == TPP_UPDATES_CELL_VALID &&
          got.seq == 42u && got.offset == 8192u);
    for (unsigned b = 0u; b < 96u; b++) {
        for (unsigned bit = 0u; bit < 8u; bit++) {
            memcpy(cell, good, 96);
            cell[b] = (uint8_t)(cell[b] ^ (1u << bit));
            CHECK(tpp_updates_record_decode(cell, &got) != TPP_UPDATES_CELL_VALID);
        }
        memcpy(cell, good, 96);
        cell[b] = (uint8_t)~cell[b];
        CHECK(tpp_updates_record_decode(cell, &got) != TPP_UPDATES_CELL_VALID);
        if (b % 13u == 0u) {
            previous_is_current(cell);
        }
    }
}

/** A record cut at any length is read as torn. */
static void cut_at_every_length(void) {
    tpp_updates_record r = sample(42u), got;
    uint8_t good[96], cell[96];
    tpp_updates_record_encode(&r, good);
    for (unsigned len = 0u; len <= 96u; len++) {
        memset(cell, 0xFF, 96);
        memcpy(cell, good, len);
        CHECK((tpp_updates_record_decode(cell, &got) == TPP_UPDATES_CELL_VALID) ==
              (len == 96u));
        if (len < 96u) {
            previous_is_current(cell);
        }
    }
}

/** A later layout is read by the fields it shares, layout 0 is torn, and a state the core
 * does not know ends the attempt as a store error. */
static void later_layouts_and_unknown_states(void) {
    tpp_updates_record r = sample(7u), got;
    uint8_t cell[96];
    uint32_t state, reason;
    r.layout = 2u;
    r.flags = 0xFFFFFE00u | TPP_UPDATES_FLAG_RESTART_TRIED;
    tpp_updates_record_encode(&r, cell);
    CHECK(tpp_updates_record_decode(cell, &got) == TPP_UPDATES_CELL_VALID &&
          got.layout == 2u && got.flags == r.flags &&
          got.offset == 8192u); /* read by the same fields */
    r.layout = 0u;              /* no version wrote layout 0 */
    tpp_updates_record_encode(&r, cell);
    CHECK(tpp_updates_record_decode(cell, &got) == TPP_UPDATES_CELL_TORN);
    r.layout = 1u;
    r.state = 77u;
    r.reason = 3u;
    tpp_updates_record_encode(&r, cell);
    CHECK(tpp_updates_record_decode(cell, &got) == TPP_UPDATES_CELL_VALID &&
          got.state == 77u);
    tpp_updates_record_effective(&got, &state, &reason);
    CHECK(state == TPP_UPDATES_STATE_FAILED && reason == TPP_UPDATES_REASON_STORE_ERROR);
    for (uint32_t s = 2u; s <= 10u; s++) {
        got.state = (uint8_t)s;
        got.reason = 31u;
        tpp_updates_record_effective(&got, &state, &reason);
        CHECK(state == s && reason == 31u);
    }
    memset(cell, 'X', 4);
    CHECK(tpp_updates_record_decode(cell, &got) == TPP_UPDATES_CELL_EMPTY);
}

/** Runs the checks of the CRC and the journal; 0 when every check passes. */
int main(void) {
    const uint8_t digits[9] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK(tpp_updates_crc32(digits, 9u) ==
          0xCBF43926u); /* the check value of CRC-32/ISO-HDLC */
    CHECK(tpp_updates_crc32(digits, 0u) == 0u);
    every_byte_flipped();
    cut_at_every_length();
    later_layouts_and_unknown_states();
    return CHECK_RESULT("journal_test");
}
