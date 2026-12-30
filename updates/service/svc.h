// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/service/svc.h The private state of the service glue (service.h) and the
 * functions its source files share. Not a public interface. @ingroup updates_service */
#ifndef TPP_UPDATES_SERVICE_SVC_H_
#define TPP_UPDATES_SERVICE_SVC_H_

#include <stdint.h>

#include "tpp/updates/service.h"
#include "tpp/updates/v1/updates.service.h"

/** Statuses of google.rpc.Code that Link names no constant for (service.md section 3). */
#define SVC_NOT_FOUND 5
/** An offer whose attempt_id exists with another manifest. */
#define SVC_ALREADY_EXISTS 6
/** The attempt ended while the call ran. */
#define SVC_ABORTED 10
/** A chunk that starts beyond the stored offset. */
#define SVC_OUT_OF_RANGE 11
/** The slot or the journal failed. */
#define SVC_DATA_LOSS 15

/** The state of the glue: the generated service, the core, the open upload call, the open
 * replay and what was published last. The hub node of the glue is the first member. */
struct tpp_updates_service {
    /// the node that takes the count of the upload items before the generated poll
    /// consumes them
    tpp_link_hub_node taker;
    updates_link svc;  /**< the generated service object */
    tpp_updates *core; /**< the device core */
    tpp_link *link;    /**< the link, from tpp_updates_use */
    /** @{ */ uint32_t used, staging;
    /**< tpp_updates_use has run; the staging buffers of the core */ /** @} */
                                                                     /** @{ */ uint32_t up_call, up_attempt; /**< the open UploadImage call (0 none) and the attempt its first item named (0 not yet) */    /** @} */
                                                                     /** @{ */ uint32_t up_next, up_end; /**< the offset expected next; the END arrived and its reply is due when the staging is drained */ /** @} */
    /** @{ */ uint32_t inflight, immediate;
    /**< items staged and not yet written; items taken that need no write (a repeat): both
     * are consumed as credit */ /** @} */
    /// the call context of the END step, kept for the late reply
    updates_link_call_ctx up_cx;
    updates_link_call_ctx rp_cx; /**< the open ReplayUpdateAttempts call */
    /** @{ */ uint32_t rp_active, rp_at, rp_end;
    /**< a replay is running; the next index of the history; the count asked for */ /** @}
                                                                                     */
    /** @{ */ uint32_t pub_state, pub_reason;
    /**< the state and reason last published as an event */ /** @} */
    uint32_t pub_offset; /**< the offset last published as progress */
    uint64_t pub_ms;     /**< when progress was last published */
};

/** The status of Link (google.rpc code) that a result of the core means for the attempt:
 * NOT_FOUND for an attempt the device does not know, else by rc. @param s the glue
 * @param rc the result of the core @param attempt_id the attempt of the call, 0 for none
 * @return 0, or the status */
int32_t svc_status_of(tpp_updates_service *s, int32_t rc, uint32_t attempt_id);
/** The status of the core now. @param s the glue @return the status */
tpp_updates_status svc_status_now(tpp_updates_service *s);
/** The latest attempt or one of the history has this id. @param s the glue
 * @param attempt_id the id @return 1 when it is known, else 0 */
int svc_known(tpp_updates_service *s, uint32_t attempt_id);
/** Registers the six unary handlers. @param s the glue @return TPP_LINK_OK, or the first
 * error */
int32_t svc_calls_serve(tpp_updates_service *s);
/** Registers the steps of UploadImage and of ReplayUpdateAttempts. @param s the glue
 * @return TPP_LINK_OK, or the first error */
int32_t svc_streams_serve(tpp_updates_service *s);
/** Registers the steps of UploadImage. @param s the glue @return TPP_LINK_OK, or the
 * error */
int32_t svc_streams_serve_upload(tpp_updates_service *s);
/** Fills a Version of the proto from the core's. @param out the message @param v the
 * version */
void svc_version(tpp_updates_v1_Version *out, const tpp_updates_version *v);
/** Fills an AttemptStatus from a record; offset is the live one for the latest attempt.
 * @param out the message @param r the record @param offset the offset to report */
void svc_attempt(tpp_updates_v1_AttemptStatus *out, const tpp_updates_record *r,
                 uint32_t offset);
/** The record that the status of the core describes. @param r the record @param st the
 * status */
void svc_record_of(tpp_updates_record *r, const tpp_updates_status *st);
/** The glue's poll step for the upload: the credit of the chunks that were written, the
 * reply of an END that waits. @param s the glue @param now_ms the clock @return non-zero
 * when it did something */
int32_t svc_upload_poll(tpp_updates_service *s, uint64_t now_ms);
/** Publishes progress and events for what the core's state shows now. @param s the glue
 * @param now_ms the clock */
void svc_publish(tpp_updates_service *s, uint64_t now_ms);

#endif /* TPP_UPDATES_SERVICE_SVC_H_ */
