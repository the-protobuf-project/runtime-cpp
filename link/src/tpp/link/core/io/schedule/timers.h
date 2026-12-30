// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/schedule/timers.h
 * Timers (spec.md section 6.5): which timer is due, in what order, and when the next one
 * is. The modules own their timers; this module asks each for its earliest deadline and
 * runs the due ones in order of deadline, ties in the order of the table of section 6.5.
 * All times are wrapping uint32_t milliseconds. An owner whose module is still a stub
 * reports no deadline.
 * @ingroup link_schedule */
#ifndef TPP_LINK_CORE_TIMERS_H_
#define TPP_LINK_CORE_TIMERS_H_

#include <stdint.h>

#include "tpp/link.h"

#ifdef __cplusplus
extern "C" {
#endif

/** tpp_link_tick after the argument checks: runs every due timer in order (HELLO,
 * retransmission, BUSY, reassembly, setup, call deadlines), then settles. @param l the
 * link @return the result of tpp_link_rx_settle */
int32_t tpp_link_timers_run(tpp_link *l);

/** The earliest deadline of every module, in wrapping milliseconds; NOT_FOUND when no
 * timer runs. tpp_link_time_abs gives the 64-bit value. @param l the link @param when
 * receives the deadline @return TPP_LINK_OK, TPP_LINK_E_NOT_FOUND, or
 * TPP_LINK_E_INVALID_ARGUMENT for a NULL when */
int32_t tpp_link_timers_next(const tpp_link *l, uint32_t *when);

/** Resolves ack_timeout, retries and the cap: 400 ms, 5, 3200 ms with progress ACKs; 2000
 * ms, 2, 8000 ms when both sides are RELIABLE; config overrides. @param l the link
 * @param timeout_ms receives the ack timeout @param retries receives the retries
 * @param cap_ms receives the cap @return the result of tpp_link_chtx_policy, or
 * TPP_LINK_E_INVALID_ARGUMENT for a NULL pointer */
int32_t tpp_link_timers_ack_policy(const tpp_link *l, uint32_t *timeout_ms,
                                   uint32_t *retries, uint32_t *cap_ms);

/** The BUSY resend delay after the BUSY of send number sends (sends = the sends made so
 * far, 1 after the first send): 100 ms, 200, 400 ... at most 3200 ms. @param sends the
 * sends made so far @param delay_ms receives the delay @return the result of
 * tpp_link_chtx_busy_delay, or TPP_LINK_E_INVALID_ARGUMENT for a NULL delay_ms or sends 0
 */
int32_t tpp_link_timers_busy_delay(uint32_t sends, uint32_t *delay_ms);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_TIMERS_H_ */
