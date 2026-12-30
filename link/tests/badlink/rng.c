// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/rng.c splitmix64 generator; see rng.h. @ingroup link_tests */
#include "link/tests/badlink/rng.h"

/// The next 32 random bits of the splitmix64 state.
uint32_t tpp_host_rng_next(uint64_t *state) {
    *state += 0x9E3779B97F4A7C15u;
    uint64_t z = *state;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9u;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBu;
    z ^= z >> 31;
    return (uint32_t)(z >> 32);
}

/// A random number below n, from the next 32 bits.
uint32_t tpp_host_rng_below(uint64_t *state, uint32_t n) {
    uint32_t r = tpp_host_rng_next(state);
    return (uint32_t)(((uint64_t)r * n) >> 32);
}

/// 1 with a chance of rate in 1000, 0 otherwise.
uint32_t tpp_host_rng_permille(uint64_t *state, uint32_t rate) {
    return tpp_host_rng_below(state, 1000u) < rate ? 1u : 0u;
}
