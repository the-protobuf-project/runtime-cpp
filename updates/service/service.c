// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/service/service.c The service glue: the attach before the link exists,
 * the use after connect, the turn of the loop, and the node that takes the credit of an
 * upload from the generated poll. @ingroup updates_service */
#include <string.h>

#include "link.table.h"
#include "svc.h" /* before codecs.inc: the codecs use the names of the generated header */
#include "codecs.inc"

/** The generated poll consumes every item that a handler took, at once. The credit of an
   upload must follow the flash write instead (transfer.md section 3), so this node comes
   first in the hub's list (tpp_link_hub_poll runs the services in the order of attach),
   takes the count of the upload slots to itself and gives it back, chunk by chunk, as the
   core writes them. @param p the glue @param now_ms the clock @return non-zero when it
   did something */
static int32_t taker_poll(void *p, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)p;
    if (s->link == NULL) {
        return 0;
    }
    for (uint32_t i = 0u; i < UPDATES_LINK_SLOTS; i++) {
        updates_link_slot *sl = &s->svc.slots[i];
        if (sl->used != 0u && sl->side == TPP_LINK_SIDE_CALLEE &&
            sl->id == UPDATES_LINK_ID_UPLOAD_IMAGE) {
            sl->taken = 0u;
        }
    }
    return svc_upload_poll(s, now_ms);
}

/** The ops of the node that takes the credit of an upload: a poll only. */
static const tpp_link_hub_ops g_taker_ops = {.poll = taker_poll};

uint32_t tpp_updates_service_size(void) {
    return (uint32_t)((sizeof(tpp_updates_service) + (TPP_UPDATES_ALIGN - 1u)) &
                      ~(size_t)(TPP_UPDATES_ALIGN - 1u));
}

int32_t tpp_updates_attach(struct tpp_link_hub *hub, void *memory, uint32_t memory_len,
                           tpp_updates *core, uint32_t stream_window,
                           tpp_updates_service **out) {
    tpp_updates_service *s;
    tpp_updates_status st;
    int32_t rc;
    if (hub == NULL || memory == NULL || core == NULL || out == NULL ||
        memory_len < tpp_updates_service_size() ||
        ((uintptr_t)memory & (TPP_UPDATES_ALIGN - 1u)) != 0u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&st, 0, sizeof st);
    st.struct_size = (uint32_t)sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
    if (tpp_updates_status_get(core, &st) != TPP_UPDATES_OK || stream_window < 1u ||
        stream_window > st.staging_count) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(memory, 0, tpp_updates_service_size());
    s = (tpp_updates_service *)memory;
    s->core = core;
    s->staging = st.staging_count;
    rc = tpp_link_hub_attach(hub, &s->taker, &link_table, &g_taker_ops, 0u);
    if (rc == TPP_LINK_OK) {
        rc = updates_link_attach(hub, &s->svc);
    }
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    *out = s;
    return TPP_UPDATES_OK;
}

int32_t tpp_updates_use(tpp_updates_service *s, struct tpp_link *link) {
    tpp_updates_status st;
    int32_t rc;
    if (s == NULL || link == NULL || s->used) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    rc = updates_link_use(&s->svc, link, &g_codecs);
    if (rc == TPP_LINK_OK) {
        rc = svc_calls_serve(s);
    }
    if (rc == TPP_LINK_OK) {
        rc = svc_streams_serve(s);
    }
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    memset(&st, 0, sizeof st);
    st.struct_size = (uint32_t)sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
    (void)tpp_updates_status_get(s->core, &st);
    s->pub_state = st.state, s->pub_reason = st.reason,
    s->pub_offset = st.offset; /* what is true at the connect is read, not published
                                  (tracking.md section 5) */
    s->link = link;
    s->used = 1u;
    return TPP_UPDATES_OK;
}

int32_t tpp_updates_service_turn(tpp_updates_service *s, uint64_t now_ms,
                                 uint64_t *wake_ms) {
    uint64_t wake;
    if (s == NULL || wake_ms == NULL) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    wake = tpp_updates_poll(s->core);
    if (s->used) {
        svc_publish(s, now_ms);
    }
    if (s->up_end && wake > now_ms + 20u) {
        wake = now_ms + 20u; /* the reply to an END waits for the last write */
    }
    *wake_ms = wake;
    return TPP_UPDATES_OK;
}
