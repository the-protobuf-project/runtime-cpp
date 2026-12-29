// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/host/hostp.h The private state of the host (host.h) and what its source files share. Not a public interface. @ingroup updates_host */
#ifndef TPP_UPDATES_HOST_HOSTP_H_
#define TPP_UPDATES_HOST_HOSTP_H_

#include <stdint.h>

#include "tpp/updates/host.h"
#include "tpp/updates/v1/updates.service.h"

/** The most records one replay keeps while it runs. */
#define HOST_MAX_REPLAY 64u

/** The answer of the call that is waited for: the status and the reply (a union of the six, for the one that was asked). */
typedef struct host_pending {
    uint32_t done;      /**< the done callback ran */
    int32_t status;     /**< 0 or the status of the call */
    union {
        tpp_updates_v1_InspectUpdateStatusResponse inspect;
        tpp_updates_v1_OfferUpdateResponse offer;
        tpp_updates_v1_ApplyUpdateResponse apply;
        tpp_updates_v1_ConfirmUpdateResponse confirm;
        tpp_updates_v1_RevertUpdateResponse revert;
        tpp_updates_v1_CancelUpdateResponse cancel;
    } r;                /**< the reply */
} host_pending;

/** The state of the host. */
struct tpp_updates_host {
    updates_link svc;                  /**< the generated service object (the host role) */
    tpp_link *link;                    /**< the link, from tpp_updates_host_use */
    tpp_updates_host_io io;            /**< how to run the link */
    uint64_t now;                      /**< the clock after the last step */
    uint32_t used;                     /**< tpp_updates_host_use has run */
    host_pending p;                    /**< the unary call that is waited for */
    tpp_updates_host_notes notes;      /**< the two topics */
    uint32_t up_call, up_open, up_done;/**< the id of the upload call, it is open, it has ended */
    tpp_updates_host_upload_reply up_reply; /**< how it ended */
    tpp_updates_record *rp_out;        /**< where the replay writes its records */
    uint32_t rp_cap, rp_count, rp_done;/**< room, records taken, the call ended */
    int32_t rp_status;                 /**< how the replay ended */
};

/** Waits until *done is set, stepping the io; the call's deadline is the limit. 0, or the local result of the io, or DEADLINE_EXCEEDED. */
int32_t host_wait(tpp_updates_host *h, const uint32_t *done, uint32_t deadline_ms);
/** The status that a finished unary call returns: 0, or its status. */
int32_t host_finish(tpp_updates_host *h, int32_t rc, uint32_t deadline_ms);
/** The streams: the upload and the replay (stream.c). */
void host_version_read(tpp_updates_version *out, const tpp_updates_v1_Version *v);
/** Fills a record from an AttemptStatus. */
void host_record_of(tpp_updates_record *r, const tpp_updates_v1_AttemptStatus *a);

#endif /* TPP_UPDATES_HOST_HOSTP_H_ */
