/**
 * @file mem.h
 * The only libc surface of the core: memcpy, memset and memcmp. On a target with no C library (a bare-metal
 * syntax check, say) the three prototypes are declared here instead of included.
 */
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
#ifdef __cplusplus
}
#endif
#endif

/** Marks a parameter of a stub as deliberately unused. */
#define TPP_LINK_UNUSED(x) ((void)(x))

#endif /* TPP_LINK_CORE_MEM_H_ */
