// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/vec/journal_run.c Runs every case of updates/vectors/journal.vec
 * through the journal functions: per verb the cases, the passed and the failed; none is
 * skipped. Usage: journal_run FILE. @ingroup updates_tests */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tpp/updates/journal.h"
#include "updates/tests/vec/vec.h"

#define MAX_CELLS 32u
/** The cells of a vector line, as a store to read them from. */
typedef struct cells_ctx {
    uint8_t c[MAX_CELLS][96];
    uint32_t n;
} cells_ctx;

/** Reads cell i of the cells of the vector. */
static int32_t read_cell(void *ctx, uint32_t i, uint8_t cell[96]) {
    const cells_ctx *c = (const cells_ctx *)ctx;
    if (i >= c->n) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    memcpy(cell, c->c[i], 96);
    return TPP_UPDATES_OK;
}

/* A record as the file writes a valid reading, in the order of the table of journal.md
 * section 2. */
static void format_record(const tpp_updates_record *r, char *out, size_t cap) {
    char d[65], t[9];
    vec_to_hex(r->image_digest, 32, d);
    vec_to_hex(r->image_tag, 4, t);
    snprintf(out, cap,
             "valid seq=%u attempt_id=%u layout=%u state=%u reason=%u slot=%u offset=%u "
             "size=%u image_digest=%s to_version=%u.%u.%u.%u from_version=%u.%u.%u.%u "
             "security_version=%u uptime_s=%u flags=%u security_floor=%u image_tag=%s",
             r->seq, r->attempt_id, r->layout, r->state, r->reason, r->slot, r->offset,
             r->size, d, r->to_version.major, r->to_version.minor, r->to_version.revision,
             r->to_version.build, r->from_version.major, r->from_version.minor,
             r->from_version.revision, r->from_version.build, r->security_version,
             r->uptime_s, r->flags, r->security_floor, t);
}

/* The words after the arrow joined with one space. */
static void expected(const vec_line *l, char *out, size_t cap) {
    out[0] = '\0';
    for (int i = l->arrow + 1; i < l->n; i++) {
        if (i > l->arrow + 1) {
            strncat(out, " ", cap - strlen(out) - 1u);
        }
        strncat(out, l->w[i], cap - strlen(out) - 1u);
    }
}

/** Reads the cell of a vector line; 1 when it has 96 bytes. */
static int one_cell(const vec_line *l, uint8_t cell[96]) {
    const char *s = vec_kv(l, 2, l->arrow, "cell");
    return s != NULL && vec_hex(s, cell, 96) == 96;
}

/** Runs one journal vector line and writes what the core got into got, to compare with
 * the line. */
static int run_case(const vec_line *l, char *got) {
    uint8_t cell[96], data[256];
    tpp_updates_record r;
    uint32_t a, b, st, rs;
    const char *s;
    got[0] = '\0';
    if (strcmp(l->w[0], "crc") == 0) {
        int n = (s = vec_kv(l, 2, l->arrow, "data")) != NULL
                    ? vec_hex(s, data, sizeof data)
                    : -1;
        if (n >= 0) {
            snprintf(got, 600, "%08X", tpp_updates_crc32(data, (uint32_t)n));
        }
    } else if (strcmp(l->w[0], "read") == 0 && one_cell(l, cell)) {
        const uint32_t k = tpp_updates_record_decode(cell, &r);
        if (k == TPP_UPDATES_CELL_VALID) {
            format_record(&r, got, 600);
        } else {
            (void)snprintf(got, 600, "%s",
                           k == TPP_UPDATES_CELL_EMPTY ? "empty" : "torn");
        }
    } else if (strcmp(l->w[0], "effective") == 0 && one_cell(l, cell) &&
               tpp_updates_record_decode(cell, &r) == TPP_UPDATES_CELL_VALID) {
        tpp_updates_record_effective(&r, &st, &rs);
        snprintf(got, 600, "state=%u reason=%u", st, rs);
    } else if (strcmp(l->w[0], "newer") == 0 &&
               vec_u32(vec_kv(l, 2, l->arrow, "a") ? vec_kv(l, 2, l->arrow, "a") : "x",
                       &a) == 0 &&
               vec_u32(vec_kv(l, 2, l->arrow, "b") ? vec_kv(l, 2, l->arrow, "b") : "x",
                       &b) == 0) {
        const int32_t n = tpp_updates_seq_newer(a, b);
        (void)snprintf(got, 600, "%s", n > 0 ? "A" : n < 0 ? "B" : "NEITHER");
    } else if (strcmp(l->w[0], "newest") == 0 &&
               vec_kv(l, 2, l->arrow, "cells") != NULL) {
        s = vec_kv(l, 2, l->arrow, "cells");
        static cells_ctx cc;
        uint32_t at = 0u;
        char hex[200];
        cc.n = 0u;
        for (const char *p = s; *p != '\0' && cc.n < MAX_CELLS;) {
            const char *e = strchr(p, ',') ? strchr(p, ',') : p + strlen(p);
            if ((size_t)(e - p) != 192u) {
                return 0;
            }
            memcpy(hex, p, 192u);
            hex[192] = '\0';
            if (vec_hex(hex, cc.c[cc.n++], 96) != 96) {
                return 0;
            }
            p = *e == ',' ? e + 1 : e;
        }
        a = (uint32_t)tpp_updates_log_newest(read_cell, &cc, cc.n, &r, &at);
        if (a == (uint32_t)TPP_UPDATES_OK) {
            snprintf(got, 600, "seq=%u", r.seq);
        } else {
            (void)snprintf(got, 600, "%s",
                           a == (uint32_t)TPP_UPDATES_E_NOT_FOUND ? "none" : "damaged");
        }
    }
    return got[0] != '\0';
}

/** Runs the journal vectors of the file named on the command line and prints the counts;
 * 0 when every case passes, 2 for a bad command line. */
int main(int argc, char **argv) {
    static const char *const verbs[] = {"crc", "read", "effective", "newer", "newest"};
    unsigned cases[6] = {0}, passed[6] = {0}, failed = 0u;
    vec_file f;
    vec_line l;
    int rc;
    if (argc != 2 || vec_open(&f, argv[1]) != 0) {
        return fprintf(stderr, "usage: journal_run journal.vec\n"), 2;
    }
    while ((rc = vec_next(&f, &l)) == 1) {
        char got[640], want[640];
        int v = 5, ok;
        if (strcmp(l.w[0], "updatevec") == 0) {
            continue;
        }
        for (int i = 0; i < 5; i++) {
            if (strcmp(l.w[0], verbs[i]) == 0) {
                v = i;
            }
        }
        ok = v < 5 && run_case(&l, got);
        expected(&l, want, sizeof want);
        ok = ok && strcmp(got, want) == 0;
        cases[v]++, passed[v] += (unsigned)ok;
        if (!ok && ++failed <= 20u) {
            printf("FAIL %s (line %u): got \"%s\"\n", l.w[1], l.line_no,
                   v < 5 ? got : "unknown verb");
        }
    }
    for (int i = 0; i < 5; i++) {
        printf("%s: %u cases, %u passed, %u failed, 0 skipped\n", verbs[i], cases[i],
               passed[i], cases[i] - passed[i]);
    }
    printf("journal.vec: %u cases, %u passed, %u failed\n",
           cases[0] + cases[1] + cases[2] + cases[3] + cases[4] + cases[5],
           passed[0] + passed[1] + passed[2] + passed[3] + passed[4], failed);
    vec_close(&f);
    return rc < 0 || failed != 0u || cases[1] == 0u ? 1 : 0;
}
