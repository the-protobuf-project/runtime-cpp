// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/mem.h
 * The only libc surface of the core: memcpy, memset and memcmp (and memmove, for the
 * security library only). On a target with no C library (a bare-metal syntax check, say)
 * the prototypes are declared here instead of included. Also two one-line helpers for the
 * sources: TPP_LINK_NOINLINE and TPP_LINK_UNUSED.
 * @ingroup link_core */
#ifndef TPP_LINK_CORE_MEM_H_
#define TPP_LINK_CORE_MEM_H_

#include <stddef.h>
#include <stdint.h>

#if defined(__has_include)
#if __has_include(<string.h>)
#include <string.h>
/** Set when the C library's string.h was included. */
#define TPP_LINK_HAVE_STRING_H 1
#endif
#else
#include <string.h>
/** Set when the C library's string.h was included. */
#define TPP_LINK_HAVE_STRING_H 1
#endif

#ifndef TPP_LINK_HAVE_STRING_H
#ifdef __cplusplus
extern "C" {
#endif
/** Copies n bytes; the regions do not overlap. */
void *memcpy(void *dst, const void *src, size_t n);
/** Fills n bytes with the byte c. */
void *memset(void *dst, int c, size_t n);
/** Compares n bytes; 0 when equal. */
int memcmp(const void *a, const void *b, size_t n);
/** Copies n bytes; the regions may overlap (only the security library uses it). */
void *memmove(void *dst, const void *src, size_t n);
#ifdef __cplusplus
}
#endif
#endif

#if defined(__GNUC__) || defined(__clang__)
/** Keeps a function out of line, so that its large locals are not in the frame of every
 * caller. The function does the same either way. */
#define TPP_LINK_NOINLINE __attribute__((noinline))
#else
/** Empty on a compiler that has no noinline attribute: the function does the same, only
 * the stack may be deeper. */
#define TPP_LINK_NOINLINE
#endif

/** Marks a parameter of a stub as deliberately unused. */
#define TPP_LINK_UNUSED(x) ((void)(x))

#endif /* TPP_LINK_CORE_MEM_H_ */
