/**
 * @file timers.c
 * Stub of the timers module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see timers.h).
 */
#include "tpp/link/core/timers.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_timers_run(tpp_link *l) {
    /* TODO(core): tpp_link_tick after the argument checks: runs every due timer in order (HELLO, retransmission, BUSY... */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_timers_next(const tpp_link *l, uint32_t *when) {
    /* TODO(core): The earliest deadline of every module, in wrapping milliseconds; NOT_FOUND when no timer runs. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(when);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_timers_ack_policy(const tpp_link *l, uint32_t *timeout_ms, uint32_t *retries, uint32_t *cap_ms) {
    /* TODO(core): Resolves ack_timeout, retries and the cap: 400 ms, 5, 3200 ms with progress ACKs; 2000 ms, 2, 8000... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(timeout_ms);
    TPP_LINK_UNUSED(retries);
    TPP_LINK_UNUSED(cap_ms);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_timers_busy_delay(uint32_t sends, uint32_t *delay_ms) {
    /* TODO(core): The BUSY resend delay before send number sends (1 = first send): 100 ms doubled each time, at most... */
    TPP_LINK_UNUSED(sends);
    TPP_LINK_UNUSED(delay_ms);
    return TPP_LINK_E_UNSUPPORTED;
}
