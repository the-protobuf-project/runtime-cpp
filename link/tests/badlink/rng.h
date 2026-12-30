// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/rng.h
 * Internal: a small seeded generator (splitmix64) with the same output on every platform,
 * so a bad-link run depends only on its seed and its inputs.
 * @ingroup link_tests */
#ifndef TPP_HOST_BADLINK_RNG_H_
#define TPP_HOST_BADLINK_RNG_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The next 32 random bits; advances *state. Any seed (0 too) is a valid state. */
uint32_t tpp_host_rng_next(uint64_t *state);

/** A value in 0..n-1 (n >= 1; 0 gives 0), without modulo bias beyond 2^-32. */
uint32_t tpp_host_rng_below(uint64_t *state, uint32_t n);

/** One draw: non-zero with probability rate/1000 (rate >= 1000 is always). */
uint32_t tpp_host_rng_permille(uint64_t *state, uint32_t rate);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_BADLINK_RNG_H_ */
