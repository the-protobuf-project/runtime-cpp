// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/host/stream.c The streams of the host: UploadImage (a client stream: the
 * chunks go out as Link gives credit, the reply ends the call) and ReplayUpdateAttempts
 * (a server stream). @ingroup updates_host */
#include <string.h>

#include "hostp.h"

/** UploadImage ended: keeps its status and, on Ok, the offset and state the device
 * answered. @param user the host @param status the status of the call @param rep the
 * reply, or null @param now_ms the clock */
static void upload_done(void *user, int32_t status,
                        const tpp_updates_v1_UploadImageResponse *rep, uint64_t now_ms) {
    tpp_updates_host *h = (tpp_updates_host *)user;
    (void)now_ms;
    memset(&h->up_reply, 0, sizeof h->up_reply);
    h->up_reply.status = status;
    if (rep != NULL && status == 0) {
        h->up_reply.stored_offset = (uint32_t)rep->stored_offset,
        h->up_reply.state = (uint32_t)rep->state,
        h->up_reply.reason = (uint32_t)rep->reason;
        h->up_reply.retry_after_s =
            rep->has_retry_delay ? (uint32_t)rep->retry_delay.seconds : 0u;
    }
    h->up_open = 0u, h->up_done = 1u;
}

int32_t tpp_updates_host_upload_open(tpp_updates_host *h) {
    int32_t rc;
    if (h == NULL || !h->used || h->up_open) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    h->up_done = 0u;
    h->notes.calls++;
    rc = updates_link_upload_image(&h->svc, upload_done, NULL, h,
                                   UPDATES_LINK_UPLOAD_IMAGE_DEFAULT_DEADLINE_MS,
                                   &h->up_call, h->now);
    if (rc == TPP_LINK_OK) {
        h->up_open = 1u;
    }
    return rc;
}

int32_t tpp_updates_host_upload_put(tpp_updates_host *h, uint32_t attempt_id,
                                    uint32_t offset, const uint8_t *data, uint32_t len) {
    tpp_updates_v1_UploadImageRequest it;
    if (h == NULL || !h->used || data == NULL || len == 0u ||
        len > sizeof it.data.bytes) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (!h->up_open) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    memset(&it, 0, sizeof it);
    it.attempt_id = (int32_t)attempt_id, it.offset = offset,
    it.data.size = (pb_size_t)len;
    memcpy(it.data.bytes, data, len);
    return updates_link_put_upload_image(&h->svc, h->up_call, &it, h->now);
}

int32_t tpp_updates_host_upload_end(tpp_updates_host *h) {
    return h == NULL || !h->up_open
               ? TPP_UPDATES_E_NOT_FOUND
               : updates_link_end_upload_image(&h->svc, h->up_call, h->now);
}

int32_t tpp_updates_host_upload_cancel(tpp_updates_host *h) {
    return h == NULL || !h->up_open
               ? TPP_UPDATES_E_NOT_FOUND
               : updates_link_cancel_upload_image(&h->svc, h->up_call, h->now);
}

int32_t tpp_updates_host_upload_poll(tpp_updates_host *h,
                                     tpp_updates_host_upload_reply *out) {
    if (h == NULL || out == NULL || (!h->up_done && !h->up_open)) {
        return -1;
    }
    if (!h->up_done) {
        return 0;
    }
    *out = h->up_reply;
    h->up_done = 0u;
    return 1;
}

/** ReplayUpdateAttempts item: keeps the record while there is room for it. @param user
 * the host @param call_id the call @param item the item @param now_ms the clock @return
 * TPP_LINK_OK */
static int32_t replay_item(void *user, uint32_t call_id,
                           const tpp_updates_v1_ReplayUpdateAttemptsResponse *item,
                           uint64_t now_ms) {
    tpp_updates_host *h = (tpp_updates_host *)user;
    (void)call_id, (void)now_ms;
    if (h->rp_count < h->rp_cap && item->has_attempt) {
        host_record_of(&h->rp_out[h->rp_count++], &item->attempt);
    }
    return TPP_LINK_OK;
}

/** ReplayUpdateAttempts ended: keeps its status. @param user the host @param status the
 * status of the call @param now_ms the clock */
static void replay_done(void *user, int32_t status, uint64_t now_ms) {
    tpp_updates_host *h = (tpp_updates_host *)user;
    (void)now_ms;
    h->rp_status = status, h->rp_done = 1u;
}

int32_t tpp_updates_host_history(tpp_updates_host *h, uint32_t max_count,
                                 tpp_updates_record *out, uint32_t cap, uint32_t *count) {
    tpp_updates_v1_ReplayUpdateAttemptsRequest req;
    uint32_t id = 0u;
    int32_t rc;
    if (h == NULL || !h->used || out == NULL || count == NULL || max_count == 0u ||
        max_count > cap) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&req, 0, sizeof req);
    req.max_count = (int32_t)max_count;
    h->notes.calls++;
    h->rp_out = out, h->rp_cap = cap, h->rp_count = h->rp_done = 0u;
    rc = updates_link_replay_update_attempts(
        &h->svc, &req, replay_item, replay_done, h,
        UPDATES_LINK_REPLAY_UPDATE_ATTEMPTS_DEFAULT_DEADLINE_MS, &id, h->now);
    if (rc == TPP_LINK_OK) {
        rc = host_wait(h, &h->rp_done,
                       UPDATES_LINK_REPLAY_UPDATE_ATTEMPTS_DEFAULT_DEADLINE_MS);
    }
    *count = h->rp_count;
    return rc != TPP_UPDATES_OK ? rc : h->rp_status;
}
