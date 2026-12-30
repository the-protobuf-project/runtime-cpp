// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/api_msg.c
 * Public entry points of messages and calls (publish, call, cancel, reply, ping): the
 * argument and ABI checks are done here; the work is delegated to the module that owns it
 * (messages.c for a publish, calls_out.c and calls_in.c for the calls, setup_ctl.c for a
 * ping). These may be called from inside a callback (api.md section 4, rule 5): they only
 * queue.
 * @ingroup link_core */
#include <stddef.h>

#include "tpp/link.h"
#include "tpp/link/core/api.h"
#include "tpp/link/core/data/call/calls_in.h"
#include "tpp/link/core/data/call/calls_out.h"
#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/session/setup.h"

/** A channel the application may send on: 1..channels-1. @param l the link @param channel
 * the channel @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT */
static int32_t app_channel(const tpp_link *l, uint32_t channel) {
    return (channel >= 1u && channel < (uint32_t)l->kept.channels)
               ? TPP_LINK_OK
               : TPP_LINK_E_INVALID_ARGUMENT;
}

int32_t tpp_link_publish(tpp_link *l, const tpp_link_publish_args *a, uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms,
                                    1u); /* the order of api.md section 4, rule 5: the
                                            handle, the due timers, then the arguments */
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (a == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    rc = tpp_link_head_check(a->struct_size, a->abi_version,
                             (uint32_t)TPP_LINK_PUBLISH_ARGS_SIZE_1_0);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if ((a->flags & ~TPP_LINK_PUB_ACK) != 0u ||
        (a->payload == NULL && a->payload_len > 0u) ||
        app_channel(l, a->channel) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return tpp_link_msg_publish(l, a);
}

int32_t tpp_link_call(tpp_link *l, const tpp_link_call_args *a, uint32_t *call_id,
                      uint64_t now_ms) {
    int32_t rc;
    if (call_id != NULL) {
        *call_id = 0u; /* the id only with OK (api.md section 2) */
    }
    rc = tpp_link_api_enter(l, now_ms, 1u); /* the handle, the due timers, then the
                                               arguments (api.md section 4, rule 5) */
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (a == NULL || call_id == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    rc = tpp_link_head_check(a->struct_size, a->abi_version,
                             (uint32_t)TPP_LINK_CALL_ARGS_SIZE_1_0);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if ((a->payload == NULL && a->payload_len > 0u) ||
        app_channel(l, a->channel) != TPP_LINK_OK || a->deadline_ms < 1u ||
        a->deadline_ms > (uint32_t)TPP_LINK_MAX_DEADLINE_MS) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return tpp_link_caller_start(l, a, call_id);
}

int32_t tpp_link_cancel(tpp_link *l, uint32_t call_id, uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms, 1u);
    return rc != TPP_LINK_OK ? rc : tpp_link_caller_cancel(l, call_id);
}

int32_t tpp_link_reply(tpp_link *l, uint32_t call_id, int32_t status,
                       const uint8_t *payload, uint32_t len, uint64_t now_ms) {
    int32_t rc =
        tpp_link_api_enter(l, now_ms, 1u); /* the handle, the due timers, then the
                                              arguments (api.md section 4, rule 5) */
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (status < 0 || status > 16 || (payload == NULL && len > 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return tpp_link_callee_reply(l, call_id, status, payload, len);
}

int32_t tpp_link_ping(tpp_link *l, void *user,
                      void (*on_result)(void *user, const tpp_link_result *r),
                      uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms, 1u);
    return rc != TPP_LINK_OK ? rc : tpp_link_ctl_ping(l, user, on_result);
}
