// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/vec/vec.c The reader of the vector files; see vec.h.
 * @ingroup updates_tests */
#include "updates/tests/vec/vec.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** Reads the whole file into memory; 0, or -1 when it cannot be read. */
int vec_open(vec_file *f, const char *path) {
    FILE *fp = fopen(path, "rb");
    long n = -1;
    memset(f, 0, sizeof *f);
    if (fp == NULL) {
        return -1;
    }
    if (fseek(fp, 0, SEEK_END) == 0) {
        n = ftell(fp);
    }
    if (n < 0 || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }
    f->text = (char *)malloc((size_t)n + 1u);
    if (f->text == NULL || fread(f->text, 1, (size_t)n, fp) != (size_t)n) {
        fclose(fp);
        vec_close(f);
        return -1;
    }
    fclose(fp);
    f->text[n] = '\0'; /* NOLINT(clang-analyzer-security.ArrayBound): n is the size that
                          ftell gave, and the block has one byte more */
    f->len = (size_t)n;
    return 0;
}

/** Frees the text of the file and clears f. */
void vec_close(vec_file *f) {
    free(f->text);
    memset(f, 0, sizeof *f);
}

/** Splits the next line that is not blank or a comment into words; 1, 0 at the end, or -1
 * for too many words. */
int vec_next(vec_file *f, vec_line *l) {
    while (f->pos < f->len) {
        char *s = f->text + f->pos, *e = s;
        char *p;
        while (*e != '\n' && *e != '\0') {
            e++;
        }
        f->pos = (size_t)(e - f->text) + 1u;
        f->line_no++;
        *e = '\0';
        if (e > s && e[-1] == '\r') {
            e[-1] = '\0';
        }
        if (*s == '#' || *s == '\0') {
            continue;
        }
        l->n = 0;
        l->line_no = f->line_no;
        for (p = s; *p != '\0';) {
            if (l->n >= VEC_MAX_WORDS) {
                return -1;
            }
            l->w[l->n++] = p;
            while (*p != ' ' && *p != '\0') {
                p++;
            }
            if (*p == ' ') {
                *p++ = '\0';
            }
        }
        for (l->arrow = 0; l->arrow < l->n && strcmp(l->w[l->arrow], "->") != 0;
             l->arrow++) {}
        return 1;
    }
    return 0;
}

/** The value of key= among the words from index from up to to, or NULL. */
const char *vec_kv(const vec_line *l, int from, int to, const char *key) {
    const size_t k = strlen(key);
    for (int i = from; i < to && i < l->n; i++) {
        if (strncmp(l->w[i], key, k) == 0 && l->w[i][k] == '=') {
            return l->w[i] + k + 1;
        }
    }
    return NULL;
}

/** The value of a hex digit, or -1. */
static int nibble(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    return -1;
}

/** Decodes hex into out (at most cap bytes): the byte count, or -1; "-" is no bytes. */
int vec_hex(const char *s, uint8_t *out, uint32_t cap) {
    const size_t n = strlen(s);
    if (strcmp(s, "-") == 0) {
        return 0;
    }
    if (n % 2u != 0u || n / 2u > cap) {
        return -1;
    }
    for (size_t i = 0u; i < n / 2u; i++) {
        const int a = nibble(s[2u * i]), b = nibble(s[2u * i + 1u]);
        if (a < 0 || b < 0) {
            return -1;
        }
        out[i] = (uint8_t)(a * 16 + b);
    }
    return (int)(n / 2u);
}

/** Reads a decimal number that fits 32 bits; 0, or -1. */
int vec_u32(const char *s, uint32_t *out) {
    char *end;
    unsigned long long v;
    if (*s < '0' || *s > '9') {
        return -1;
    }
    v = strtoull(s, &end, 10);
    if (*end != '\0' || v > 0xFFFFFFFFull) {
        return -1;
    }
    *out = (uint32_t)v;
    return 0;
}

/** Reads a version major.minor.revision.build; 0, or -1. */
int vec_version(const char *s, tpp_updates_version *v) {
    uint32_t n[4];
    char buf[40];
    char *p = buf;
    if (strlen(s) >= sizeof buf) {
        return -1;
    }
    memcpy(buf, s, strlen(s) + 1u);
    for (int i = 0; i < 4; i++) {
        char *dot = strchr(p, '.');
        if (i < 3 ? dot == NULL : dot != NULL) {
            return -1;
        }
        if (dot != NULL) {
            *dot = '\0';
        }
        if (vec_u32(p, &n[i]) != 0) {
            return -1;
        }
        if (dot != NULL) {
            p = dot + 1;
        }
    }
    if (n[0] > 255u || n[1] > 255u || n[2] > 65535u) {
        return -1;
    }
    v->major = (uint8_t)n[0];
    v->minor = (uint8_t)n[1];
    v->revision = (uint16_t)n[2];
    v->build = n[3];
    return 0;
}

/** Writes the bytes as upper-case hex with a NUL into out (2n+1 bytes). */
void vec_to_hex(const uint8_t *b, uint32_t n, char *out) {
    static const char d[] = "0123456789ABCDEF";
    for (uint32_t i = 0u; i < n; i++) {
        out[(size_t)2u * i] = d[b[i] >> 4];
        out[2u * i + 1u] = d[b[i] & 15u];
    }
    out[(size_t)2u * n] = '\0';
}
