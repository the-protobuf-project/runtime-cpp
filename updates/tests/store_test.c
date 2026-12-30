// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/store_test.c The cell tests of tests.md section 7 for the fake
   flash and the fake store: the strict rules of section 1, a ring wrapped more than twice
   with a cut at every operation of every append (the three modes, the three torn variants
   of a program), the history with 8, 4 and 32 records, and the blob.
   @ingroup updates_tests */
#include <string.h>

#include "tpp/updates/journal.h"
#include "updates/tests/check.h"
#include "updates/tests/fake/store.h"

/** A cut, a fake flash and a store over it. */
typedef struct rig {
    fake_cut cut;
    fake_flash fl;
    fake_store st;
} rig;

/** A fake flash of ju journal units and hu history units of 512 bytes, and a store over
 * it. */
static void rig_init(rig *r, uint32_t ju, uint32_t hu) {
    fake_cut_arm(&r->cut, 0u, FAKE_CUT_NONE, 0u);
    CHECK(fake_flash_init(&r->fl, (ju + hu + 1u) * 512u, 512u, 16u, &r->cut) == 0);
    CHECK(fake_store_init(&r->st, &r->fl, 0u, ju, hu) == 0);
}

/** Encodes a record with sequence number seq into cell. */
static void make_cell(uint32_t seq, uint8_t cell[96]) {
    tpp_updates_record r;
    memset(&r, 0, sizeof r);
    r.seq = seq, r.layout = 1u, r.state = 3u, r.offset = seq * 4u;
    tpp_updates_record_encode(&r, cell);
}

/** The fake flash keeps the rules of NOR flash: writes only clear bits, in whole units,
 * and only an erase sets them. */
static void flash_rules(void) {
    rig r;
    uint8_t d[32], got[32];
    rig_init(&r, 2u, 2u);
    memset(d, 0x0F, sizeof d);
    CHECK(fake_flash_program(&r.fl, 0u, d, 16u) == 0 && r.fl.violations == 0u);
    CHECK(fake_flash_program(&r.fl, 0u, d, 16u) != 0 &&
          r.fl.violations == 1u); /* a byte programmed twice */
    CHECK(fake_flash_program(&r.fl, 24u, d, 16u) != 0 &&
          r.fl.violations == 2u); /* not aligned to write_unit */
    CHECK(fake_flash_program(&r.fl, 32u, d, 8u) != 0 &&
          r.fl.violations == 3u); /* not a multiple of write_unit */
    r.fl.mem[64] = 0x00;
    memset(d, 0xFF, sizeof d);
    CHECK(fake_flash_program(&r.fl, 64u, d, 16u) != 0 &&
          r.fl.violations == 4u); /* a program that sets a bit */
    CHECK(fake_flash_erase(&r.fl, 100u) != 0 &&
          r.fl.violations == 5u); /* an erase not at a unit */
    CHECK(fake_flash_erase(&r.fl, 0u) == 0 && fake_flash_blank(&r.fl, 0u, 512u) &&
          fake_flash_program(&r.fl, 0u, d, 16u) == 0); /* erased: programmable again */
    fake_flash_read(&r.fl, 512u, got, 16u);
    CHECK(got[0] == 0xFFu && got[15] == 0xFFu); /* erased flash reads 0xFF */
    r.cut.at = r.cut.count + 1u, r.cut.mode = FAKE_CUT_TORN;
    CHECK(fake_flash_erase(&r.fl, 0u) != 0 &&
          r.cut.dead); /* a cut erase: half cleared, the rest random and dirty */
    CHECK(fake_flash_blank(&r.fl, 0u, 256u) && !fake_flash_blank(&r.fl, 256u, 256u) &&
          r.fl.dirty[300] == 1u);
    CHECK(fake_flash_erase(&r.fl, 0u) != 0); /* the power is off: nothing happens */
    fake_cut_restart(&r.cut);
    CHECK(fake_flash_erase(&r.fl, 0u) == 0 && fake_flash_blank(&r.fl, 0u, 512u) &&
          r.fl.violations == 5u);
    fake_flash_free(&r.fl);
}

/* Appends cells 1..n of a log without a cut. */
static void fill(rig *r, uint32_t log, uint32_t n) {
    uint8_t c[96];
    for (uint32_t i = 1u; i <= n; i++) {
        make_cell(i, c);
        CHECK(r->st.ops.log_append(&r->st, log, c) == 0);
    }
}

/* After a restart: the newest valid seq of the log, that the valid cells behind it run
 * down by one, and that they and the torn ones that a cut left are at least min(seq,
 * keeps); 0 when there is none. */
static uint32_t newest(rig *r, uint32_t log) {
    uint8_t c[96];
    tpp_updates_record rec;
    uint32_t seq = 0u, run = 0u, prev = 0u, torn = 0u;
    for (uint32_t i = 0u; r->st.ops.log_read(&r->st, log, i, c) == 0; i++) {
        if (tpp_updates_record_decode(c, &rec) !=
            TPP_UPDATES_CELL_VALID) { /* a cell that a cut left stays in the ring and
                                         takes a place */
            torn++;
            continue;
        }
        if (seq == 0u) {
            seq = rec.seq;
        } else {
            CHECK(rec.seq == prev - 1u);
        }
        prev = rec.seq, run++;
    }
    CHECK(
        run + torn >=
            (seq < fake_store_keeps(&r->st, log) ? seq : fake_store_keeps(&r->st, log)) &&
        torn <= 2u);
    return seq;
}

/** Appends n cells with a power cut at write j of append n; returns how many cuts were
 * tried. The store must read back every cell before the cut. */
static unsigned cuts_in_append(uint32_t n, uint32_t j, uint32_t mode, uint32_t variant,
                               uint32_t ju, uint32_t hu) {
    rig r;
    uint8_t c[96];
    uint32_t seq;
    rig_init(&r, ju, hu);
    fill(&r, 0u, n - 1u);
    r.cut.at = r.cut.count + j, r.cut.mode = mode, r.cut.variant = variant;
    make_cell(n, c);
    r.st.ops.log_append(&r.st, 0u, c);
    fake_cut_restart(&r.cut);
    CHECK(fake_store_init(&r.st, &r.fl, 0u, ju, hu) ==
          0); /* a new store over the same flash: nothing is in RAM */
    seq = newest(&r, 0u);
    CHECK(seq == n || seq == n - 1u); /* the newest complete cell survives, and the new
                                         one is whole or not there */
    make_cell(seq + 1u, c);
    CHECK(r.st.ops.log_append(&r.st, 0u, c) == 0 && newest(&r, 0u) == seq + 1u &&
          r.fl.violations == 0u);
    fake_flash_free(&r.fl);
    return 1u;
}

/** A ring that wraps twice and a half, with a power cut at every write of every append,
 * still reads back in order. */
static void ring_wrapped_with_a_cut_at_every_append(void) {
    unsigned trials = 0u;
    for (uint32_t n = 1u; n <= 26u;
         n++) { /* 2 units of 5 cells: 26 appends wrap the ring twice and a half */
        rig r;
        uint32_t ops;
        rig_init(&r, 2u, 2u);
        fill(&r, 0u, n - 1u);
        ops = r.cut.count;
        {
            uint8_t c[96];
            make_cell(n, c);
            r.st.ops.log_append(&r.st, 0u, c);
        }
        ops = r.cut.count - ops;
        for (uint32_t j = 1u; j <= ops; j++) {
            const uint32_t kind = r.cut.kinds[r.cut.count - ops + j];
            trials += cuts_in_append(n, j, FAKE_CUT_BEFORE, 0u, 2u, 2u) +
                      cuts_in_append(n, j, FAKE_CUT_AFTER, 0u, 2u, 2u);
            for (uint32_t v = 0u; v < (kind == FAKE_OP_PROGRAM ? 3u : 1u); v++) {
                trials += cuts_in_append(n, j, FAKE_CUT_TORN, v, 2u, 2u);
            }
        }
        fake_flash_free(&r.fl);
    }
    CHECK(trials > 150u);
    printf("store_test: ring: %u cut runs, each restored and appended to\n", trials);
}

/** History rings of three sizes keep their newest cells. */
static void history_sizes(void) {
    static const uint32_t kN[3] = {8u, 4u, 32u}, kUnits[3] = {3u, 2u, 8u};
    for (int t = 0; t < 3; t++) {
        rig r;
        uint8_t c[96];
        rig_init(&r, 2u, kUnits[t]);
        CHECK(fake_store_keeps(&r.st, 1u) >= kN[t]);
        fill(&r, 1u, 3u * kN[t] + 7u);
        for (uint32_t i = 0u; i < kN[t]; i++) {
            tpp_updates_record rec;
            CHECK(r.st.ops.log_read(&r.st, 1u, i, c) == 0 &&
                  tpp_updates_record_decode(c, &rec) == TPP_UPDATES_CELL_VALID &&
                  rec.seq == 3u * kN[t] + 7u - i);
        }
        CHECK(r.st.ops.log_read(&r.st, 0u, 0u, c) == TPP_UPDATES_E_NOT_FOUND &&
              r.fl.violations == 0u); /* the journal is its own ring */
        fake_flash_free(&r.fl);
    }
}

/** A power cut at each write of a blob leaves the old blob or the new one, never a mix.
 */
static void blob_cuts(void) {
    uint8_t a[184], b[184], got[256];
    uint32_t len = 0u;
    memset(a, 0xA1, sizeof a), memset(b, 0xB2, sizeof b);
    for (uint32_t mode = FAKE_CUT_BEFORE; mode <= FAKE_CUT_AFTER; mode++) {
        for (uint32_t j = 1u; j <= 3u; j++) {
            rig r;
            int32_t rc;
            rig_init(&r, 2u, 2u);
            CHECK(r.st.ops.blob_read(&r.st, got, sizeof got, &len) ==
                  TPP_UPDATES_E_NOT_FOUND);
            CHECK(r.st.ops.blob_write(&r.st, a, 184u) == 0 &&
                  r.st.ops.blob_read(&r.st, got, sizeof got, &len) == 0 && len == 184u &&
                  memcmp(got, a, 184u) == 0);
            r.cut.at = r.cut.count + j, r.cut.mode = mode, r.cut.variant = 1u;
            r.st.ops.blob_write(&r.st, b, 184u);
            fake_cut_restart(&r.cut);
            rc = r.st.ops.blob_read(&r.st, got, sizeof got, &len);
            CHECK(rc == TPP_UPDATES_E_NOT_FOUND ||
                  (rc == 0 && len == 184u &&
                   (memcmp(got, a, 184u) == 0 ||
                    memcmp(got, b, 184u) ==
                        0))); /* none, the old one or the new one: never a mix */
            CHECK(r.fl.violations == 0u);
            fake_flash_free(&r.fl);
        }
    }
}

/** Runs the checks of the fake store; 0 when every check passes. */
int main(void) {
    flash_rules();
    ring_wrapped_with_a_cut_at_every_append();
    history_sizes();
    blob_cuts();
    return CHECK_RESULT("store_test");
}
