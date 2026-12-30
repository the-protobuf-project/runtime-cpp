// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/api_io.c
 * Public entry points of the three loops (transport events, set_mtu, receive, tick,
 * poll_send): the argument and ABI checks are done here; the work is delegated to the
 * module that owns it. Every one of them first runs the timers that are due (spec.md
 * section 1): that is done once, by tpp_link_api_enter (api_cfg.c), for these and for the
 * entry points of api_msg.c.
 * @ingroup link_core */
#include <stddef.h>

#include "tpp/link.h"
#include "tpp/link/core/api.h"
#include "tpp/link/core/session/hello.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/io/receive/receive.h"
#include "tpp/link/core/io/schedule/scheduler.h"
#include "tpp/link/core/io/schedule/timers.h"
#include "tpp/link/core/io/trace_pkt.h"

int32_t tpp_link_transport_up(tpp_link *l, uint32_t nonce, uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms, 0u);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    return nonce == 0u ? TPP_LINK_E_INVALID_ARGUMENT : tpp_link_hello_up(l, nonce);
}

int32_t tpp_link_transport_down(tpp_link *l, uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms, 0u);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    return tpp_link_hello_down(l);
}

int32_t tpp_link_close(tpp_link *l, uint32_t reason, uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms, 0u);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (reason > 255u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return tpp_link_hello_close(l, reason);
}

int32_t tpp_link_set_mtu(tpp_link *l, uint32_t mtu, uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(
        l, now_ms,
        0u); /* the due timers first; BAD_STATE inside a callback and after deinit */
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (tpp_link_cfg_mtu(&l->kept, mtu) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    rc = tpp_link_sched_set_mtu(l, mtu);
    (void)tpp_link_rx_settle(l); /* a loss with the cause MTU is taken now: completions,
                                    then SESSION_LOST, before the return */
    return rc;
}

int32_t tpp_link_receive(tpp_link *l, const uint8_t *data, uint32_t len,
                         uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms, 0u);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    return (data == NULL && len > 0u) ? TPP_LINK_E_INVALID_ARGUMENT
                                      : tpp_link_rx_input(l, data, len);
}

int32_t tpp_link_tick(tpp_link *l, uint64_t now_ms) {
    return tpp_link_api_enter(l, now_ms, 0u); /* it runs the due timers */
}

uint64_t tpp_link_next_deadline(const tpp_link *l) {
    uint32_t when;
    if (l == NULL || tpp_link_is_dead(l) ||
        tpp_link_timers_next(l, &when) != TPP_LINK_OK) {
        return TPP_LINK_NO_DEADLINE;
    }
    return tpp_link_time_abs(l, when);
}

int32_t tpp_link_poll_send(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *out_len,
                           uint64_t now_ms) {
    int32_t rc;
    if (out_len != NULL) {
        *out_len = 0u;
    }
    rc = tpp_link_api_enter(l, now_ms, 0u); /* the handle and the due timers come before
                                               the arguments (api.md section 4, rule 5) */
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (out_len == NULL || out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (cap < tpp_link_cfg_wire_size(&l->kept, l->session.mtu)) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    rc = tpp_link_sched_next(l, out, cap, out_len);
    if (rc == TPP_LINK_OK) {
        TPP_LINK_TR_PKT_OUT(l, out, *out_len);
    }
    return rc;
}
