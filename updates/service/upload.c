// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/service/upload.c UploadImage, the client stream (transfer.md sections 3,
   5 and 8): the first item names the attempt and opens the upload in the core, each item
   is staged by the core and consumed as credit when its chunk was written, and the reply
   to the END follows the last write. The glue's own node gives the credit (service.c).
   @ingroup updates_service */
#include <string.h>

#include "svc.h"

/** Ends the call with a status and no payload; the open call is forgotten. @param s the
 * glue @param cx the call @param status its status @param now_ms the clock */
static void end_call(tpp_updates_service *s, const updates_link_call_ctx *cx,
                     int32_t status, uint64_t now_ms) {
    (void)updates_link_reply_upload_image(cx, status, NULL, now_ms);
    s->up_call = s->up_attempt = s->up_end = 0u;
}

/** UploadImage starts: FailedPrecondition while another upload is open; otherwise this
 * call becomes the upload. @param user the glue @param cx the call @param now_ms the
 * clock @return TPP_LINK_OK */
static int32_t on_start(void *user, const updates_link_call_ctx *cx, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    if (s->up_call != 0u &&
        s->up_call !=
            cx->call_id) { /* a call is open: the one that is not the call of this id */
        (void)updates_link_reply_upload_image(cx, TPP_LINK_STATUS_FAILED_PRECONDITION,
                                              NULL, now_ms);
        return TPP_LINK_OK;
    }
    if (tpp_updates_credit(s->core) <
        s->staging) { /* chunks of an earlier call are still staged: a pause (service.md
                         section 3) */
        (void)updates_link_reply_upload_image(cx, TPP_LINK_STATUS_UNAVAILABLE, NULL,
                                              now_ms);
        return TPP_LINK_OK;
    }
    s->up_call = cx->call_id, s->up_attempt = s->up_end = s->inflight = s->immediate = 0u;
    return TPP_LINK_OK;
}

/** The first item: the upload opens in the core. A refusal of the precheck is an answer,
 * not a fault (service.md section 4). @param s the glue @param cx the call @param attempt
 * the attempt the item names @param now_ms the clock @return 1 when the upload is open, 0
 * when the call was answered */
static int open_upload(tpp_updates_service *s, const updates_link_call_ctx *cx,
                       uint32_t attempt, uint64_t now_ms) {
    tpp_updates_v1_UploadImageResponse rep;
    tpp_updates_reply rp;
    const int32_t rc = tpp_updates_upload_open(s->core, attempt, &rp);
    if (rc != TPP_UPDATES_OK) {
        end_call(s, cx,
                 rc == TPP_UPDATES_E_WOULD_BLOCK ? TPP_LINK_STATUS_UNAVAILABLE
                                                 : svc_status_of(s, rc, attempt),
                 now_ms);
        return 0;
    }
    if (rp.decision == TPP_UPDATES_DECISION_REFUSED) {
        memset(&rep, 0, sizeof rep);
        rep.attempt_id = (int32_t)attempt, rep.stored_offset = rp.offset,
        rep.state = (tpp_updates_v1_UpdateState)rp.state,
        rep.reason = (tpp_updates_v1_UpdateReason)rp.reason;
        rep.has_retry_delay = rp.retry_after_s != 0u;
        rep.retry_delay.seconds = rp.retry_after_s;
        (void)updates_link_reply_upload_image(cx, 0, &rep, now_ms);
        s->up_call = s->up_attempt = 0u;
        return 0;
    }
    s->up_attempt = attempt, s->up_next = rp.offset;
    return 1;
}

/** UploadImage item: the first opens the attempt; each one's bytes go to the core, and
 * the credit the core gives back goes to the host. @param user the glue @param cx the
 * call @param it the item @param now_ms the clock @return TPP_LINK_OK, or TPP_LINK_E_BUSY
 * when the core has no room */
static int32_t on_item(void *user, const updates_link_call_ctx *cx,
                       const tpp_updates_v1_UploadImageRequest *it, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    const uint32_t before = tpp_updates_credit(s->core);
    int32_t rc;
    if (cx->call_id != s->up_call) {
        return TPP_LINK_OK; /* an item of a call that this glue ended already */
    }
    if (s->up_attempt == 0u &&
        (it->attempt_id == 0 || !open_upload(s, cx, (uint32_t)it->attempt_id, now_ms))) {
        if (s->up_call == cx->call_id) {
            end_call(s, cx, TPP_LINK_STATUS_INVALID_ARGUMENT, now_ms);
        }
        return TPP_LINK_OK;
    }
    if ((uint32_t)it->attempt_id != s->up_attempt || it->offset < 0 ||
        it->data.size == 0u) {
        return end_call(s, cx, TPP_LINK_STATUS_INVALID_ARGUMENT, now_ms), TPP_LINK_OK;
    }
    if ((uint64_t)it->offset > s->up_next) {
        return end_call(s, cx, SVC_OUT_OF_RANGE, now_ms), TPP_LINK_OK;
    }
    rc = tpp_updates_upload(s->core, s->up_attempt, (uint32_t)it->offset, it->data.bytes,
                            it->data.size);
    if (rc == TPP_UPDATES_E_WOULD_BLOCK) {
        return TPP_LINK_E_BUSY; /* does not happen while the stream window is within the
                                   staging count */
    }
    if (rc != TPP_UPDATES_OK) {
        tpp_updates_status st;
        memset(&st, 0, sizeof st);
        st.struct_size = (uint32_t)sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
        (void)tpp_updates_status_get(s->core, &st);
        end_call(s, cx,
                 rc == TPP_UPDATES_E_BAD_STATE && st.state == TPP_UPDATES_STATE_FAILED
                     ? SVC_ABORTED
                     : svc_status_of(s, rc, 0u),
                 now_ms);
        return TPP_LINK_OK;
    }
    if (tpp_updates_credit(s->core) < before) {
        s->inflight++; /* staged: its credit comes after the write */
    } else {
        s->immediate++; /* already there (a repeat): no write, so its credit comes now */
    }
    if ((uint64_t)it->offset + it->data.size > s->up_next) {
        s->up_next = (uint32_t)it->offset + it->data.size;
    }
    return TPP_LINK_OK;
}

/** UploadImage end: the reply waits until the last write is done (svc_upload_poll).
 * @param user the glue @param cx the call @param now_ms the clock @return TPP_LINK_OK */
static int32_t on_end(void *user, const updates_link_call_ctx *cx, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    (void)now_ms;
    if (cx->call_id != s->up_call) {
        return TPP_LINK_OK;
    }
    s->up_end = 1u, s->up_cx = *cx; /* the reply follows the last write (transfer.md
                                       section 8): svc_upload_poll */
    return TPP_LINK_OK;
}

/** The call ended without the glue (cancelled, deadline, session lost): the staged chunks
 * are still written, a new call may open. @param user the glue @param cx the call
 * @param status its status @param now_ms the clock */
static void on_ended(void *user, const updates_link_call_ctx *cx, int32_t status,
                     uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    (void)status, (void)now_ms;
    if (cx->call_id == s->up_call) {
        s->up_call = s->up_attempt = s->up_end = 0u;
    }
}

int32_t svc_upload_poll(tpp_updates_service *s, uint64_t now_ms) {
    const uint32_t cur = s->staging - tpp_updates_credit(s->core);
    uint32_t n = s->immediate;
    int32_t any = 0;
    if (cur < s->inflight) {
        n += s->inflight - cur,
            s->inflight = cur; /* the chunks written since the last turn */
    }
    s->immediate = 0u;
    if (n != 0u && s->up_call != 0u) {
        (void)tpp_link_consume(s->link, TPP_LINK_SIDE_CALLEE, s->up_call, n,
                               now_ms); /* NOT_FOUND: the call ended meanwhile */
        any = 1;
    }
    if (s->up_end && cur == 0u) {
        tpp_updates_v1_UploadImageResponse rep;
        tpp_updates_status st;
        memset(&st, 0, sizeof st);
        st.struct_size = (uint32_t)sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
        (void)tpp_updates_status_get(s->core, &st);
        memset(&rep, 0, sizeof rep);
        rep.attempt_id = (int32_t)s->up_attempt, rep.stored_offset = st.offset,
        rep.state = (tpp_updates_v1_UpdateState)st.state,
        rep.reason = (tpp_updates_v1_UpdateReason)st.reason;
        if (updates_link_reply_upload_image(&s->up_cx, 0, &rep, now_ms) !=
            TPP_LINK_E_WOULD_BLOCK) {
            s->up_call = s->up_attempt = s->up_end = 0u,
            any = 1; /* else the next poll tries again */
        }
    }
    return any;
}

/** The steps of UploadImage that the glue serves. */
static const updates_link_upload_image_steps g_upload_steps = {
    .start = on_start, .item = on_item, .end = on_end, .ended = on_ended};

int32_t svc_streams_serve_upload(tpp_updates_service *s) {
    return updates_link_serve_upload_image(&s->svc, &g_upload_steps, s);
}
