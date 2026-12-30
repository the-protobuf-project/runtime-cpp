// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/vec/vec.h The line format of updates/vectors of the link
 * repository (its README.md): the words of a line, the key=value pairs, hex, numbers and
 * versions. Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_VEC_H_
#define TPP_UPDATES_TESTS_VEC_H_

#include <stddef.h>
#include <stdint.h>

#include "tpp/updates/manifest.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The most words of a line (a case line of the files has at most about 30). */
#define VEC_MAX_WORDS 48

/** A vector file in memory, read line by line. */
typedef struct vec_file {
    char *text;       /**< the file, with each line end turned into a zero byte */
    size_t len, pos;  /**< its length and the place of the next line */
    unsigned line_no; /**< the number of the line that vec_next gave last */
} vec_file;

/** One line cut into words. */
typedef struct vec_line {
    char *w[VEC_MAX_WORDS]; /**< the words, as zero-terminated strings inside the file */
    int n;                  /**< how many */
    int arrow;              /**< the index of the word "->", or n when there is none */
    unsigned line_no;       /**< the number of the line */
} vec_line;

/** Reads the whole file; 0, or -1 when it cannot be read. */
int vec_open(vec_file *f, const char *path);
/** Frees the file. */
void vec_close(vec_file *f);
/** The next line that is not blank and not a comment: 1, or 0 at the end, or -1 for a
 * line of too many words. */
int vec_next(vec_file *f, vec_line *l);
/** The value of key= among the words from index from up to (not including) to, or NULL.
 */
const char *vec_kv(const vec_line *l, int from, int to, const char *key);
/** Decodes hex into out (at most cap bytes): the byte count, or -1 for odd length, a bad
 * digit or too much. "-" is no bytes. */
int vec_hex(const char *s, uint8_t *out, uint32_t cap);
/** Decimal number: 0, or -1. */
int vec_u32(const char *s, uint32_t *out);
/** A version "major.minor.revision.build": 0, or -1. */
int vec_version(const char *s, tpp_updates_version *v);
/** Writes bytes as upper-case hex into out (2n+1 bytes). */
void vec_to_hex(const uint8_t *b, uint32_t n, char *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_VEC_H_ */
