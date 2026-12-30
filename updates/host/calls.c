// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/host/calls.c The unary calls of the host and the replay of the history:
 * each issues the call, steps the io until the reply (or Link's deadline) and returns 0
 * or the status. @ingroup updates_host */
#include <string.h>

#include "hostp.h"

/** Defines NAME_done, the done callback of a unary call: it keeps the status and, on Ok,
 * the reply in the FIELD of the pending answer. */
#define DONE(NAME, TYPE, FIELD)                                          \
    static void NAME##_done(void *user, int32_t status, const TYPE *rep, \
                            uint64_t now_ms) {                           \
        host_pending *p = (host_pending *)user;                          \
        (void)now_ms;                                                    \
        p->status = status;                                              \
        if (rep != NULL && status == 0)                                  \
            p->r.FIELD = *rep;                                           \
        p->done = 1u;                                                    \
    }
DONE(inspect, tpp_updates_v1_InspectUpdateStatusResponse, inspect)
DONE(offer, tpp_updates_v1_OfferUpdateResponse, offer)
DONE(apply, tpp_updates_v1_ApplyUpdateResponse, apply)
DONE(confirm, tpp_updates_v1_ConfirmUpdateResponse, confirm)
DONE(revert, tpp_updates_v1_RevertUpdateResponse, revert)
DONE(cancel, tpp_updates_v1_CancelUpdateResponse, cancel)

/** Starts a call of the host: clears the answer of the last one and counts it;
 * InvalidArgument for a host that is not in use. @param h the host @return OK, or
 * InvalidArgument */
static int32_t begin(tpp_updates_host *h) {
    if (h == NULL || !h->used) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&h->p, 0, sizeof h->p);
    h->notes.calls++;
    return TPP_UPDATES_OK;
}

int32_t tpp_updates_host_inspect(tpp_updates_host *h, uint32_t attempt_id,
                                 tpp_updates_status *out) {
    tpp_updates_v1_InspectUpdateStatusRequest req;
    uint32_t id = 0u;
    int32_t rc = begin(h);
    if (rc != TPP_UPDATES_OK || out == NULL) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&req, 0, sizeof req);
    req.attempt_id = (int32_t)attempt_id;
    rc = host_finish(
        h,
        updates_link_inspect_update_status(
            &h->svc, &req, inspect_done, &h->p,
            UPDATES_LINK_INSPECT_UPDATE_STATUS_DEFAULT_DEADLINE_MS, &id, h->now),
        UPDATES_LINK_INSPECT_UPDATE_STATUS_DEFAULT_DEADLINE_MS);
    if (rc == 0) {
        const tpp_updates_v1_InspectUpdateStatusResponse *r = &h->p.r.inspect;
        tpp_updates_record rec;
        memset(out, 0, sizeof *out);
        out->struct_size = (uint32_t)sizeof *out,
        out->abi_version = TPP_UPDATES_ABI_VERSION;
        host_version_read(&out->running, &r->device.running_version);
        out->security_floor = (uint32_t)r->device.security_floor,
        out->slot_capacity = (uint32_t)r->device.slot_capacity,
        out->max_chunk = (uint32_t)r->device.max_chunk;
        out->running_confirmed = r->device.running_confirmed,
        out->capabilities = (uint32_t)r->device.capabilities,
        out->erase_size = (uint32_t)r->device.erase_size,
        out->hw_rev = (uint32_t)r->device.hw_rev;
        memcpy(out->product_id, r->device.product_id.bytes,
               r->device.product_id.size < 16u ? r->device.product_id.size : 16u);
        out->state = TPP_UPDATES_STATE_IDLE;
        if (r->has_attempt) {
            host_record_of(&rec, &r->attempt);
            out->state = rec.state, out->reason = rec.reason,
            out->attempt_id = rec.attempt_id, out->offset = rec.offset,
            out->size = rec.size;
            out->to_version = rec.to_version, out->from_version = rec.from_version,
            out->security_version = rec.security_version, out->reset_reason = rec.flags;
            memcpy(out->image_digest, rec.image_digest, 32);
        }
    }
    return rc;
}

/** Fills a reply with a decision, a reason and a state, and zeroes the rest. @param out
 * the reply @param decision a tpp_updates_decision @param reason a tpp_updates_reason
 * @param state a tpp_updates_state */
static void reply_of(tpp_updates_reply *out, uint32_t decision, uint32_t reason,
                     uint32_t state) {
    memset(out, 0, sizeof *out);
    out->decision = decision, out->reason = reason, out->state = state;
}

int32_t tpp_updates_host_offer(tpp_updates_host *h, uint32_t attempt_id,
                               const uint8_t *body, uint32_t key_id, const uint8_t *sig,
                               uint32_t preferred_chunk, tpp_updates_reply *out) {
    tpp_updates_v1_OfferUpdateRequest req;
    uint32_t id = 0u;
    int32_t rc = begin(h);
    if (rc != TPP_UPDATES_OK || body == NULL || sig == NULL || out == NULL) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&req, 0, sizeof req);
    req.attempt_id = (int32_t)attempt_id, req.has_manifest = true,
    req.preferred_chunk = (int32_t)preferred_chunk, req.manifest.key_id = key_id;
    req.manifest.body.size = 108u, req.manifest.signature.size = 64u;
    memcpy(req.manifest.body.bytes, body, 108),
        memcpy(req.manifest.signature.bytes, sig, 64);
    rc = host_finish(h,
                     updates_link_offer_update(
                         &h->svc, &req, offer_done, &h->p,
                         UPDATES_LINK_OFFER_UPDATE_DEFAULT_DEADLINE_MS, &id, h->now),
                     UPDATES_LINK_OFFER_UPDATE_DEFAULT_DEADLINE_MS);
    if (rc == 0) {
        const tpp_updates_v1_OfferUpdateResponse *r = &h->p.r.offer;
        reply_of(out, (uint32_t)r->decision, (uint32_t)r->reason, (uint32_t)r->state);
        out->offset = (uint32_t)r->offset, out->chunk_size = (uint32_t)r->chunk_size,
        out->current_attempt_id = (uint32_t)r->current_attempt_id;
        out->retry_after_s = r->has_retry_delay ? (uint32_t)r->retry_delay.seconds : 0u;
    }
    return rc;
}

int32_t tpp_updates_host_apply(tpp_updates_host *h, uint32_t attempt_id,
                               uint32_t reboot_delay_ms, tpp_updates_reply *out) {
    tpp_updates_v1_ApplyUpdateRequest req;
    uint32_t id = 0u;
    int32_t rc = begin(h);
    if (rc != TPP_UPDATES_OK || out == NULL) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&req, 0, sizeof req);
    req.attempt_id = (int32_t)attempt_id, req.has_reboot_delay = reboot_delay_ms != 0u;
    req.reboot_delay.seconds = reboot_delay_ms / 1000u,
    req.reboot_delay.nanos = (int32_t)(reboot_delay_ms % 1000u * 1000000u);
    rc = host_finish(h,
                     updates_link_apply_update(
                         &h->svc, &req, apply_done, &h->p,
                         UPDATES_LINK_APPLY_UPDATE_DEFAULT_DEADLINE_MS, &id, h->now),
                     UPDATES_LINK_APPLY_UPDATE_DEFAULT_DEADLINE_MS);
    if (rc == 0) {
        reply_of(out, (uint32_t)h->p.r.apply.decision, (uint32_t)h->p.r.apply.reason,
                 (uint32_t)h->p.r.apply.state);
    }
    return rc;
}

int32_t tpp_updates_host_confirm(tpp_updates_host *h, uint32_t attempt_id,
                                 uint32_t *state) {
    tpp_updates_v1_ConfirmUpdateRequest req;
    uint32_t id = 0u;
    int32_t rc = begin(h);
    if (rc != TPP_UPDATES_OK || state == NULL) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&req, 0, sizeof req);
    req.attempt_id = (int32_t)attempt_id;
    rc = host_finish(h,
                     updates_link_confirm_update(
                         &h->svc, &req, confirm_done, &h->p,
                         UPDATES_LINK_CONFIRM_UPDATE_DEFAULT_DEADLINE_MS, &id, h->now),
                     UPDATES_LINK_CONFIRM_UPDATE_DEFAULT_DEADLINE_MS);
    if (rc == 0) {
        *state = (uint32_t)h->p.r.confirm.state;
    }
    return rc;
}

int32_t tpp_updates_host_revert(tpp_updates_host *h, uint32_t attempt_id,
                                uint32_t *state) {
    tpp_updates_v1_RevertUpdateRequest req;
    uint32_t id = 0u;
    int32_t rc = begin(h);
    if (rc != TPP_UPDATES_OK || state == NULL) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&req, 0, sizeof req);
    req.attempt_id = (int32_t)attempt_id;
    rc = host_finish(h,
                     updates_link_revert_update(
                         &h->svc, &req, revert_done, &h->p,
                         UPDATES_LINK_REVERT_UPDATE_DEFAULT_DEADLINE_MS, &id, h->now),
                     UPDATES_LINK_REVERT_UPDATE_DEFAULT_DEADLINE_MS);
    if (rc == 0) {
        *state = (uint32_t)h->p.r.revert.state;
    }
    return rc;
}

int32_t tpp_updates_host_cancel(tpp_updates_host *h, uint32_t attempt_id,
                                uint32_t *state) {
    tpp_updates_v1_CancelUpdateRequest req;
    uint32_t id = 0u;
    int32_t rc = begin(h);
    if (rc != TPP_UPDATES_OK || state == NULL) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&req, 0, sizeof req);
    req.attempt_id = (int32_t)attempt_id;
    rc = host_finish(h,
                     updates_link_cancel_update(
                         &h->svc, &req, cancel_done, &h->p,
                         UPDATES_LINK_CANCEL_UPDATE_DEFAULT_DEADLINE_MS, &id, h->now),
                     UPDATES_LINK_CANCEL_UPDATE_DEFAULT_DEADLINE_MS);
    if (rc == 0) {
        *state = (uint32_t)h->p.r.cancel.state;
    }
    return rc;
}
