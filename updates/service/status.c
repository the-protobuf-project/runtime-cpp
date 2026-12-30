// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/service/status.c What the calls of the service answer with (svc.h): the
   messages filled from the core's status and records, whether the device knows an
   attempt, and the status of Link that a result of the core means.
   @ingroup updates_service */
#include <string.h>

#include "svc.h"

void svc_version(tpp_updates_v1_Version *out, const tpp_updates_version *v) {
    out->major = v->major, out->minor = v->minor, out->revision = v->revision,
    out->build = v->build;
}

void svc_record_of(tpp_updates_record *r, const tpp_updates_status *st) {
    memset(r, 0, sizeof *r);
    r->attempt_id = st->attempt_id, r->state = (uint8_t)st->state,
    r->reason = (uint8_t)st->reason, r->offset = st->offset, r->size = st->size;
    r->to_version = st->to_version, r->from_version = st->from_version,
    r->security_version = st->security_version, r->flags = st->reset_reason;
    memcpy(r->image_digest, st->image_digest, 32);
}

void svc_attempt(tpp_updates_v1_AttemptStatus *out, const tpp_updates_record *r,
                 uint32_t offset) {
    memset(out, 0, sizeof *out);
    out->attempt_id = (int32_t)r->attempt_id,
    out->state = (tpp_updates_v1_UpdateState)r->state,
    out->reason = (tpp_updates_v1_UpdateReason)r->reason;
    out->offset = offset, out->size = r->size,
    out->security_version = r->security_version,
    out->reset_reason = (int32_t)(r->flags & TPP_UPDATES_FLAG_RESET_MASK);
    out->has_previous_version = out->has_target_version = true;
    svc_version(&out->previous_version, &r->from_version);
    svc_version(&out->target_version, &r->to_version);
    out->image_digest.size = 32u;
    memcpy(out->image_digest.bytes, r->image_digest, 32);
}

tpp_updates_status svc_status_now(tpp_updates_service *s) {
    tpp_updates_status st;
    memset(&st, 0, sizeof st);
    st.struct_size = (uint32_t)sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
    (void)tpp_updates_status_get(s->core, &st);
    return st;
}

int svc_known(tpp_updates_service *s, uint32_t attempt_id) {
    tpp_updates_record r;
    if (svc_status_now(s).attempt_id == attempt_id) {
        return 1;
    }
    for (uint32_t i = 0u; tpp_updates_history_get(s->core, i, &r) == TPP_UPDATES_OK;
         i++) {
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
    if ((rc == TPP_UPDATES_E_BAD_STATE || rc == TPP_UPDATES_E_INVALID_ARGUMENT) &&
        attempt_id != 0u && !svc_known(s, attempt_id)) {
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
    return rc == TPP_UPDATES_E_NO_SPACE ? TPP_LINK_STATUS_RESOURCE_EXHAUSTED
                                        : TPP_LINK_STATUS_INTERNAL;
}
