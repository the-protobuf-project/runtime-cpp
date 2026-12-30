// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/service/calls.c The six unary calls of the service (service.md sections 3 to 5): each makes one call of the core and answers with the status of the table, and the attempt that the
   call names must be one the device knows (NOT_FOUND otherwise). A repeat after a lost reply is answered by the core as service.md section 5 says. @ingroup updates_service */
#include <string.h>

#include "svc.h"

void svc_version(tpp_updates_v1_Version *out, const tpp_updates_version *v) {
    out->major = v->major, out->minor = v->minor, out->revision = v->revision, out->build = v->build;
}

void svc_record_of(tpp_updates_record *r, const tpp_updates_status *st) {
    memset(r, 0, sizeof *r);
    r->attempt_id = st->attempt_id, r->state = (uint8_t)st->state, r->reason = (uint8_t)st->reason, r->offset = st->offset, r->size = st->size;
    r->to_version = st->to_version, r->from_version = st->from_version, r->security_version = st->security_version, r->flags = st->reset_reason;
    memcpy(r->image_digest, st->image_digest, 32);
}

void svc_attempt(tpp_updates_v1_AttemptStatus *out, const tpp_updates_record *r, uint32_t offset) {
    memset(out, 0, sizeof *out);
    out->attempt_id = (int32_t)r->attempt_id, out->state = (tpp_updates_v1_UpdateState)r->state, out->reason = (tpp_updates_v1_UpdateReason)r->reason;
    out->offset = offset, out->size = r->size, out->security_version = r->security_version,
    out->reset_reason = (int32_t)(r->flags & TPP_UPDATES_FLAG_RESET_MASK);
    out->has_previous_version = out->has_target_version = true;
    svc_version(&out->previous_version, &r->from_version);
    svc_version(&out->target_version, &r->to_version);
    out->image_digest.size = 32u;
    memcpy(out->image_digest.bytes, r->image_digest, 32);
}

/** The status of the core now. @param s the glue @return the status */
static tpp_updates_status status_of(tpp_updates_service *s) {
    tpp_updates_status st;
    memset(&st, 0, sizeof st);
    st.struct_size = (uint32_t)sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
    (void)tpp_updates_status_get(s->core, &st);
    return st;
}

int svc_known(tpp_updates_service *s, uint32_t attempt_id) {
    tpp_updates_record r;
    if (status_of(s).attempt_id == attempt_id) {
        return 1;
    }
    for (uint32_t i = 0u; tpp_updates_history_get(s->core, i, &r) == TPP_UPDATES_OK; i++) {
        if (r.attempt_id == attempt_id) {
            return 1;
        }
    }
    return 0;
}

int32_t svc_status_of(tpp_updates_service *s, int32_t rc, uint32_t attempt_id) {
    if (rc == TPP_UPDATES_OK) {
        return 0;
    }
    if ((rc == TPP_UPDATES_E_BAD_STATE || rc == TPP_UPDATES_E_INVALID_ARGUMENT) && attempt_id != 0u && !svc_known(s, attempt_id)) {
        return SVC_NOT_FOUND;
    }
    if (rc == TPP_UPDATES_E_BAD_STATE) {
        return TPP_LINK_STATUS_FAILED_PRECONDITION;
    }
    if (rc == TPP_UPDATES_E_INVALID_ARGUMENT) {
        return TPP_LINK_STATUS_INVALID_ARGUMENT;
    }
    if (rc == TPP_UPDATES_E_NOT_FOUND) {
        return SVC_NOT_FOUND;
    }
    if (rc == TPP_UPDATES_E_ALREADY_EXISTS) {
        return SVC_ALREADY_EXISTS;
    }
    if (rc == TPP_UPDATES_E_IO || rc == TPP_UPDATES_E_CORRUPT) {
        return SVC_DATA_LOSS;
    }
    return rc == TPP_UPDATES_E_NO_SPACE ? TPP_LINK_STATUS_RESOURCE_EXHAUSTED : TPP_LINK_STATUS_INTERNAL;
}

/** InspectUpdateStatus: the state, offset and outcome of the attempt asked about, from the core's records. @param user the glue @param cx the call @param req the request @param now_ms the clock @return TPP_LINK_OK, or TPP_LINK_E_BUSY when the reply could not go out */
static int32_t on_inspect(void *user, const updates_link_call_ctx *cx, const tpp_updates_v1_InspectUpdateStatusRequest *req, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    tpp_updates_v1_InspectUpdateStatusResponse rep;
    const tpp_updates_status st = status_of(s);
    tpp_updates_record r;
    uint32_t offset = st.offset;
    int32_t code = 0;
    memset(&rep, 0, sizeof rep);
    rep.has_device = rep.device.has_running_version = true;
    memcpy(rep.device.product_id.bytes, st.product_id, 16), rep.device.product_id.size = 16u;
    rep.device.hw_rev = (int32_t)st.hw_rev, rep.device.security_floor = st.security_floor, rep.device.running_confirmed = st.running_confirmed != 0u;
    rep.device.capabilities = (int32_t)st.capabilities, rep.device.max_chunk = (int32_t)st.max_chunk, rep.device.slot_capacity = st.slot_capacity,
    rep.device.erase_size = st.erase_size;
    svc_version(&rep.device.running_version, &st.running);
    svc_record_of(&r, &st);
    if (req->attempt_id != 0 && (uint32_t)req->attempt_id != st.attempt_id) { /* an older attempt: from the history */
        code = SVC_NOT_FOUND;
        for (uint32_t i = 0u; tpp_updates_history_get(s->core, i, &r) == TPP_UPDATES_OK; i++) {
            if (r.attempt_id == (uint32_t)req->attempt_id) {
                code = 0, offset = r.offset;
            }
            if (code == 0) {
                break;
            }
        }
    }
    rep.has_attempt = st.attempt_id != 0u || (req->attempt_id != 0 && code == 0);
    if (rep.has_attempt) {
        svc_attempt(&rep.attempt, &r, offset);
    }
    return updates_link_reply_inspect_update_status(cx, code, code == 0 ? &rep : NULL, now_ms) == TPP_LINK_OK ? TPP_LINK_OK : TPP_LINK_E_BUSY;
}

/** OfferUpdate: gives the signed manifest to the core and answers its decision; InvalidArgument without a manifest. @param user the glue @param cx the call @param req the request @param now_ms the clock @return TPP_LINK_OK, or TPP_LINK_E_BUSY when the reply could not go out */
static int32_t on_offer(void *user, const updates_link_call_ctx *cx, const tpp_updates_v1_OfferUpdateRequest *req, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    tpp_updates_v1_OfferUpdateResponse rep;
    tpp_updates_reply rp;
    const tpp_updates_v1_SignedManifest *m = &req->manifest;
    const int32_t rc = req->has_manifest ? tpp_updates_offer(s->core, (uint32_t)req->attempt_id, m->body.bytes, m->body.size, (uint32_t)m->key_id,
                                                             m->signature.bytes, m->signature.size, (uint32_t)req->preferred_chunk, &rp)
                                         : TPP_UPDATES_E_INVALID_ARGUMENT;
    const int32_t code = req->attempt_id == 0 || req->manifest.key_id < 0 ? TPP_LINK_STATUS_INVALID_ARGUMENT : svc_status_of(s, rc, 0u);
    memset(&rep, 0, sizeof rep);
    if (code == 0) {
        rep.decision = (tpp_updates_v1_Decision)rp.decision, rep.reason = (tpp_updates_v1_UpdateReason)rp.reason,
        rep.state = (tpp_updates_v1_UpdateState)rp.state;
        rep.offset = rp.offset, rep.chunk_size = (int32_t)rp.chunk_size, rep.current_attempt_id = (int32_t)rp.current_attempt_id;
        rep.has_retry_delay = rp.retry_after_s != 0u;
        rep.retry_delay.seconds = rp.retry_after_s;
    }
    return updates_link_reply_offer_update(cx, code, code == 0 ? &rep : NULL, now_ms) == TPP_LINK_OK ? TPP_LINK_OK : TPP_LINK_E_BUSY;
}

/** ApplyUpdate: the core answers after the precheck and the signature (ACCEPTED, state READY); the read-back runs in the polls of the glue and its end is published as an event. @param user the glue @param cx the call @param req the request @param now_ms the clock @return TPP_LINK_OK, or TPP_LINK_E_BUSY when the reply could not go out */
static int32_t on_apply(void *user, const updates_link_call_ctx *cx, const tpp_updates_v1_ApplyUpdateRequest *req, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    tpp_updates_v1_ApplyUpdateResponse rep;
    tpp_updates_reply rp;
    const uint64_t delay = req->has_reboot_delay && req->reboot_delay.seconds >= 0
                               ? (uint64_t)req->reboot_delay.seconds * 1000u + (uint64_t)req->reboot_delay.nanos / 1000000u
                               : 0u;
    const int32_t rc = delay > 60000u ? TPP_UPDATES_E_INVALID_ARGUMENT : tpp_updates_apply(s->core, (uint32_t)req->attempt_id, (uint32_t)delay, &rp);
    const int32_t code = svc_status_of(s, rc, (uint32_t)req->attempt_id);
    memset(&rep, 0, sizeof rep);
    if (code == 0) {
        rep.decision = (tpp_updates_v1_Decision)rp.decision, rep.reason = (tpp_updates_v1_UpdateReason)rp.reason,
        rep.state = (tpp_updates_v1_UpdateState)rp.state;
    }
    return updates_link_reply_apply_update(cx, code, code == 0 ? &rep : NULL, now_ms) == TPP_LINK_OK ? TPP_LINK_OK : TPP_LINK_E_BUSY;
}

/** The state of the attempt that the call names: the latest one, else the history's. @param s the glue @param attempt_id the id @return its state, or 0 when it is not known */
static uint32_t state_of(tpp_updates_service *s, uint32_t attempt_id) {
    const tpp_updates_status st = status_of(s);
    tpp_updates_record r;
    if (st.attempt_id == attempt_id) {
        return st.state;
    }
    for (uint32_t i = 0u; tpp_updates_history_get(s->core, i, &r) == TPP_UPDATES_OK; i++) {
        if (r.attempt_id == attempt_id) {
            return r.state;
        }
    }
    return 0u;
}

/** ConfirmUpdate: confirms the trial of the attempt and answers the state it is in. @param user the glue @param cx the call @param req the request @param now_ms the clock @return TPP_LINK_OK, or TPP_LINK_E_BUSY when the reply could not go out */
static int32_t on_confirm(void *user, const updates_link_call_ctx *cx, const tpp_updates_v1_ConfirmUpdateRequest *req, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    tpp_updates_v1_ConfirmUpdateResponse rep;
    const int32_t code = svc_status_of(s, tpp_updates_confirm_trial(s->core, (uint32_t)req->attempt_id), (uint32_t)req->attempt_id);
    memset(&rep, 0, sizeof rep);
    rep.state = (tpp_updates_v1_UpdateState)state_of(s, (uint32_t)req->attempt_id);
    return updates_link_reply_confirm_update(cx, code, code == 0 ? &rep : NULL, now_ms) == TPP_LINK_OK ? TPP_LINK_OK : TPP_LINK_E_BUSY;
}

/** RevertUpdate: reverts the attempt (a repeat of a revert is answered with its state) and answers the state. @param user the glue @param cx the call @param req the request @param now_ms the clock @return TPP_LINK_OK, or TPP_LINK_E_BUSY when the reply could not go out */
static int32_t on_revert(void *user, const updates_link_call_ctx *cx, const tpp_updates_v1_RevertUpdateRequest *req, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    tpp_updates_v1_RevertUpdateResponse rep;
    int32_t code;
    memset(&rep, 0, sizeof rep);
    if (state_of(s, (uint32_t)req->attempt_id) == TPP_UPDATES_STATE_ROLLED_BACK) {
        code = 0; /* a repeat: the answer is the state */
    } else {
        code = svc_status_of(s, tpp_updates_revert(s->core, (uint32_t)req->attempt_id), (uint32_t)req->attempt_id);
    }
    rep.state = (tpp_updates_v1_UpdateState)state_of(s, (uint32_t)req->attempt_id);
    return updates_link_reply_revert_update(cx, code, code == 0 ? &rep : NULL, now_ms) == TPP_LINK_OK ? TPP_LINK_OK : TPP_LINK_E_BUSY;
}

/** CancelUpdate: cancels the attempt; an attempt that already ended is answered Ok with its state. @param user the glue @param cx the call @param req the request @param now_ms the clock @return TPP_LINK_OK, or TPP_LINK_E_BUSY when the reply could not go out */
static int32_t on_cancel(void *user, const updates_link_call_ctx *cx, const tpp_updates_v1_CancelUpdateRequest *req, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    tpp_updates_v1_CancelUpdateResponse rep;
    const uint32_t id = (uint32_t)req->attempt_id, before = state_of(s, id);
    const int32_t code =
        before >= TPP_UPDATES_STATE_CONFIRMED ? 0 : svc_status_of(s, tpp_updates_cancel(s->core, id), id); /* an ended attempt: OK with the state it has */
    memset(&rep, 0, sizeof rep);
    rep.state = (tpp_updates_v1_UpdateState)state_of(s, id);
    return updates_link_reply_cancel_update(cx, code, code == 0 ? &rep : NULL, now_ms) == TPP_LINK_OK ? TPP_LINK_OK : TPP_LINK_E_BUSY;
}

int32_t svc_calls_serve(tpp_updates_service *s) {
    int32_t rc = updates_link_serve_inspect_update_status(&s->svc, on_inspect, s);
    if (rc == TPP_LINK_OK) {
        rc = updates_link_serve_offer_update(&s->svc, on_offer, s);
    }
    if (rc == TPP_LINK_OK) {
        rc = updates_link_serve_apply_update(&s->svc, on_apply, s);
    }
    if (rc == TPP_LINK_OK) {
        rc = updates_link_serve_confirm_update(&s->svc, on_confirm, s);
    }
    if (rc == TPP_LINK_OK) {
        rc = updates_link_serve_revert_update(&s->svc, on_revert, s);
    }
    return rc == TPP_LINK_OK ? updates_link_serve_cancel_update(&s->svc, on_cancel, s) : rc;
}
