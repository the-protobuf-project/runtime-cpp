// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/ticks_probe.h
 * The widening of ticks.h over a fake tick source, for ticks_test.cc only.
 * @ingroup link_os */
#ifndef TPP_LINK_PLATFORMS_OS_FREERTOS_TICKS_PROBE_H_
#define TPP_LINK_PLATFORMS_OS_FREERTOS_TICKS_PROBE_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
/** Sets the widening to its start (no half-period seen). */
void tpp_ticks_probe_reset(void);
/** The widening of the count ticks, as the kernel's clock gives it. @param ticks the
 * 32-bit count @return the 64-bit count */
uint64_t tpp_ticks_probe_widen(uint32_t ticks);
/** The same, when another caller widens the later count (the half turn that the first
 * count has not reached) after this call has read its count, before it goes on.
 * @param ticks the 32-bit count that this call reads @param later the later count that
 * the other caller widens @return the 64-bit count of this call */
uint64_t tpp_ticks_probe_widen_overtaken(uint32_t ticks, uint32_t later);
/** The milliseconds of ticks at hz ticks per second. @param ticks the 64-bit count
 * @param hz the ticks per second @return the milliseconds */
uint64_t tpp_ticks_probe_ms(uint64_t ticks, uint32_t hz);
#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_OS_FREERTOS_TICKS_PROBE_H_ */
