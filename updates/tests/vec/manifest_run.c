// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/vec/manifest_run.c Runs every case of updates/vectors/manifest.vec
   through the manifest codec and the crypto table: per verb the cases, the passed and the
   failed; none is skipped. The device lines are read by manifest_dev.c. Usage:
   manifest_run FILE.   A case that disagrees with the document is a failure here and a
   finding in .scratch/lead/updates. @ingroup updates_tests */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "updates/tests/crypto/openssl_crypto.h"
#include "updates/tests/vec/manifest_dev.h"
#include "updates/tests/vec/reason_names.h"
#include "updates/tests/vec/vec.h"

/** The cases and passes of one verb, for the summary. */
typedef struct stat_row {
    const char *verb;
    unsigned cases, passed;
} stat_row;

/* offer: the answer of the checks, and sigcheck as a fact about the data. */
static int run_offer(const vec_line *l, const manifest_dev *base, tpp_test_keys *keys,
                     const tpp_updates_crypto_ops *ops0, char *why) {
    manifest_dev d = *base;
    tpp_updates_crypto_ops ops = *ops0;
    uint8_t body[256], sig[160];
    const char *sb = vec_kv(l, 2, l->arrow, "body"), *ss = vec_kv(l, 2, l->arrow, "sig"),
               *sk = vec_kv(l, 2, l->arrow, "key_id"),
               *sc = vec_kv(l, 2, l->arrow, "sigcheck");
    uint32_t key_id = 0u, r;
    int bl, sl;
    if (sb == NULL || ss == NULL || sk == NULL || sc == NULL || l->arrow + 2 != l->n) {
        return snprintf(why, 160, "malformed line"), 0;
    }
    bl = vec_hex(sb, body, sizeof body);
    sl = vec_hex(ss, sig, sizeof sig);
    if (bl < 0 || sl < 0 || vec_u32(sk, &key_id) != 0 ||
        manifest_dev_apply(&d, l, 2, l->arrow, "body,sig,key_id,sigcheck") != 0) {
        return snprintf(why, 160, "bad key or value"), 0;
    }
    ops.sig_algs = d.algs;
    r = tpp_updates_manifest_check(&d.f, &ops, body, (uint32_t)bl, key_id, sig,
                                   (uint32_t)sl, NULL);
    if (strcmp(reason_name(r), l->w[l->arrow + 1]) != 0) {
        return snprintf(why, 160, "answer %s, file says %s", reason_name(r),
                        l->w[l->arrow + 1]),
               0;
    }
    {
        const int32_t v = ops0->verify(keys, TPP_UPDATES_SIG_ED25519, key_id, body,
                                       (uint32_t)bl, sig, (uint32_t)sl);
        const char *fact = v == TPP_UPDATES_OK              ? "OK"
                           : v == TPP_UPDATES_E_UNKNOWN_KEY ? "-"
                                                            : "FAIL";
        if (strcmp(fact, sc) != 0) {
            return snprintf(why, 160, "sigcheck %s, file says %s", fact, sc), 0;
        }
    }
    return 1;
}

/* fields: the 108 bytes read by the table, compared word by word with the file. */
static int run_fields(const vec_line *l, char *why) {
    uint8_t body[256];
    tpp_updates_manifest m;
    char out[1024], exp[1024], h1[17], h2[65], h3[33], h4[33];
    const char *sb = vec_kv(l, 2, l->arrow, "body");
    int bl = sb != NULL ? vec_hex(sb, body, sizeof body) : -1, n = 0;
    if (bl != 108 || tpp_updates_manifest_read(body, 108, &m) != 0) {
        return snprintf(why, 160, "no 108 bytes"), 0;
    }
    vec_to_hex(body, 8, h1), vec_to_hex(m.image_digest, 32, h2),
        vec_to_hex(m.product_id, 16, h3), vec_to_hex(m.audience, 16, h4);
    n = snprintf(out, sizeof out,
                 "magic=%s layout=%u digest_alg=%u sig_alg=%u target=%u image_size=%u "
                 "image_digest=%s version=%u.%u.%u.%u",
                 h1, m.layout, m.digest_alg, m.sig_alg, m.target, m.image_size, h2,
                 m.version.major, m.version.minor, m.version.revision, m.version.build);
    snprintf(out + n, sizeof out - (size_t)n,
             " min_current_version=%u.%u.%u.%u security_version=%u hw_mask=%u "
             "product_id=%s audience=%s flags=%u",
             m.min_current_version.major, m.min_current_version.minor,
             m.min_current_version.revision, m.min_current_version.build,
             m.security_version, m.hw_mask, h3, h4, m.flags);
    exp[0] = '\0';
    for (int i = l->arrow + 1; i < l->n; i++) {
        strcat(strcat(exp, i > l->arrow + 1 ? " " : ""), l->w[i]);
    }
    return strcmp(out, exp) == 0 ? 1
                                 : (snprintf(why, 160, "read differs from the file"), 0);
}

/* verify: an Ed25519 verification with a public key given in the line. */
static int run_verify(const vec_line *l, char *why) {
    uint8_t pub[32], msg[64], sig[160];
    const char *p = vec_kv(l, 2, l->arrow, "pub"), *m = vec_kv(l, 2, l->arrow, "msg"),
               *s = vec_kv(l, 2, l->arrow, "sig");
    const int ml = m != NULL ? vec_hex(m, msg, sizeof msg) : -1,
              sl = s != NULL ? vec_hex(s, sig, sizeof sig) : -1;
    if (p == NULL || ml < 0 || sl < 0 || vec_hex(p, pub, 32) != 32) {
        return snprintf(why, 160, "malformed line"), 0;
    }
    return tpp_test_ed25519_verify(pub, msg, (uint32_t)ml, sig, (uint32_t)sl) ==
                   (strcmp(l->w[l->arrow + 1], "OK") == 0)
               ? 1
               : (snprintf(why, 160, "verdict differs"), 0);
}

/** Runs the manifest vectors of the file named on the command line and prints the counts;
 * 0 when every case passes, 2 for a bad command line. */
int main(int argc, char **argv) {
    vec_file f;
    vec_line l;
    manifest_dev base;
    tpp_test_keys keys;
    tpp_updates_crypto_ops ops;
    stat_row rows[] = {
        {"offer", 0, 0}, {"fields", 0, 0}, {"verify", 0, 0}, {"other", 0, 0}};
    unsigned failed = 0u;
    int rc;
    memset(&base, 0, sizeof base);
    memset(&keys, 0, sizeof keys);
    base.f.struct_size = (uint32_t)sizeof base.f;
    base.f.abi_version = TPP_UPDATES_ABI_VERSION;
    tpp_test_crypto(&ops, &keys);
    if (argc != 2 || vec_open(&f, argv[1]) != 0) {
        return fprintf(stderr, "usage: manifest_run manifest.vec\n"), 2;
    }
    while ((rc = vec_next(&f, &l)) == 1) {
        char why[160] = "";
        int ok = 0;
        stat_row *r = &rows[3];
        if (strcmp(l.w[0], "updatevec") == 0) {
            continue;
        }
        if (strcmp(l.w[0], "pubkey") == 0 || strcmp(l.w[0], "device") == 0) {
            uint8_t pub[32];
            uint32_t id = 0u, alg = 0u;
            if (l.w[0][0] == 'p') {
                ok = vec_u32(vec_kv(&l, 1, l.n, "id"), &id) == 0 &&
                     vec_u32(vec_kv(&l, 1, l.n, "alg"), &alg) == 0 &&
                     vec_hex(vec_kv(&l, 1, l.n, "pub"), pub, 32) == 32 &&
                     tpp_test_keys_add(&keys, id, alg, pub) == 0;
            } else {
                ok = manifest_dev_apply(&base, &l, 1, l.n, "") == 0;
            }
            if (!ok) {
                printf("FAIL line %u: bad setting line\n", l.line_no), failed++;
            }
            continue;
        }
        if (strcmp(l.w[0], "offer") == 0) {
            r = &rows[0], ok = run_offer(&l, &base, &keys, &ops, why);
        } else if (strcmp(l.w[0], "fields") == 0) {
            r = &rows[1], ok = run_fields(&l, why);
        } else if (strcmp(l.w[0], "verify") == 0) {
            r = &rows[2], ok = run_verify(&l, why);
        } else {
            snprintf(why, sizeof why, "unknown verb");
        }
        r->cases++, r->passed += (unsigned)ok;
        if (!ok && ++failed <= 20u) {
            printf("FAIL %s (line %u): %s\n", l.w[1], l.line_no, why);
        }
    }
    for (int i = 0; i < 4; i++) {
        if (rows[i].cases > 0u || i < 3) {
            printf("%s: %u cases, %u passed, %u failed, 0 skipped\n", rows[i].verb,
                   rows[i].cases, rows[i].passed, rows[i].cases - rows[i].passed);
        }
    }
    printf("manifest.vec: %u cases, %u passed, %u failed\n",
           rows[0].cases + rows[1].cases + rows[2].cases + rows[3].cases,
           rows[0].passed + rows[1].passed + rows[2].passed + rows[3].passed, failed);
    vec_close(&f);
    return rc < 0 || failed != 0u || rows[0].cases == 0u ? 1 : 0;
}
