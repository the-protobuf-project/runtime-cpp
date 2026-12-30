// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/include/tpp/updates/host.h
 * The host of the updates capability, the updater's side, in C: the generated host-side
 * service tpp.updates.v1.Updates on a Link, as calls that wait for their answer (this
 * header) and the update procedure above them (tpp_updates_host_run, see run.h). The
 * calls are what service.md describes, one function each; they run the link through an io
 * that the application gives, so the same code runs over the memory pair of a test, over
 * UDP and over any other driver. The header names no type of Link. One thread of control.
 * The procedure above the calls (run.h) is what an updater uses; the calls are for a test
 * or a tool that does one step.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_HOST_H_
#define TPP_UPDATES_HOST_H_

#include <stdint.h>

#include "tpp/updates/core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** A hub of Link services (tpp/link_hub.h): only a pointer to it is used here, so this
 * header needs no Link header. */
struct tpp_link_hub;
/** A link (tpp/link.h): only a pointer to it is used here. */
struct tpp_link;

/** The host; its content is private and sits in the memory that the application gives. */
typedef struct tpp_updates_host tpp_updates_host;

/** What a call returns when it is not OK: a positive number is the status of the call
 * (google.rpc.Code, service.md section 3, with DEADLINE_EXCEEDED 4 and UNAVAILABLE 14
 * from Link); a negative one is a local result. */
#define TPP_UPDATES_HOST_DEADLINE_EXCEEDED 4
/** A status of a call: the attempt is not known to the device. */
#define TPP_UPDATES_HOST_NOT_FOUND 5
/** A status of an offer: the attempt_id exists on the device with another manifest
 * (service.md section 5). */
#define TPP_UPDATES_HOST_ALREADY_EXISTS 6
/** A status of a call: the state of the attempt does not allow the call. */
#define TPP_UPDATES_HOST_FAILED_PRECONDITION 9
/** A status of a call: a chunk started beyond the stored offset. */
#define TPP_UPDATES_HOST_OUT_OF_RANGE 11
/** A status of a call: the device asks for a pause (staged chunks are still being
 * written). */
#define TPP_UPDATES_HOST_UNAVAILABLE 14

/** How the host runs the link: one step of everything that must move while a call waits
 * (the host's own link; in a test the device's too). */
typedef struct tpp_updates_host_io {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< the caller's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    /// passed to step
    void *user;
    /** Runs the link once and sets *now_ms to the clock after the step (it never goes
     * back). OK, or an error that ends the wait. */
    int32_t (*step)(void *user, uint64_t *now_ms);
} tpp_updates_host_io;

/** What the device told by itself since the host was used: the two topics. */
typedef struct tpp_updates_host_notes {
    /** @{ */ uint32_t progress, events;
    /**< messages of PublishUpdateProgress and of PublishUpdateEvent received */ /** @} */
    /** @{ */ uint32_t event_attempt, event_state, event_reason;
    /**< the latest event: the attempt, a tpp_updates_state, a tpp_updates_reason */ /** @} */
    uint32_t progress_offset; /**< the offset of the latest progress */
    /// calls issued in all: the unary ones, each UploadImage and each replay
    uint32_t calls;
} tpp_updates_host_notes;

/** What the end of an UploadImage call says. */
typedef struct tpp_updates_host_upload_reply {
    /// 0 or the status of the call (see TPP_UPDATES_HOST_DEADLINE_EXCEEDED)
    int32_t status;
    uint32_t stored_offset; /**< bytes the device holds, from the reply */
    uint32_t state;         /**< a tpp_updates_state */
    /// a tpp_updates_reason: why the upload ended without a byte (BUSY, BATTERY_LOW),
    /// else 0
    uint32_t reason;
    uint32_t retry_after_s; /**< a hint with that reason */
} tpp_updates_host_upload_reply;

/** Bytes of memory that tpp_updates_host_attach needs, aligned to TPP_UPDATES_ALIGN.
 * @return the bytes */
uint32_t tpp_updates_host_size(void);
/** Before the link exists: puts the host service on hub. The link needs
 * TPP_UPDATES_SERVICE_CHANNELS channels and a stream_window of at least 1.
 * INVALID_ARGUMENT for a NULL, a short or misaligned memory, a hub that holds another
 * table than the one the host was built for (the table of the application's run); else
 * the code of the hub. @param hub the hub of the link @param memory the caller memory,
 * aligned to TPP_UPDATES_ALIGN @param memory_len its bytes @param out receives the host
 * @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_host_attach(struct tpp_link_hub *hub, void *memory,
                                uint32_t memory_len, tpp_updates_host **out);
/** After the link is connected: gives the link and the io to the host, takes the two
 * topics and makes the first step of the io (it gives the clock). INVALID_ARGUMENT for a
 * NULL or a host that is in use. @param h the host @param link the connected link
 * @param io the io the host steps while it waits @return TPP_UPDATES_OK, or an error code
 * as above */
int32_t tpp_updates_host_use(tpp_updates_host *h, struct tpp_link *link,
                             const tpp_updates_host_io *io);
/** The topics seen so far. @param h the host @return the topics seen so far */
tpp_updates_host_notes tpp_updates_host_notes_get(const tpp_updates_host *h);
/** The clock as the last step of the io gave it. @param h the host @return the clock, as
 * the last step of the io gave it */
uint64_t tpp_updates_host_now(const tpp_updates_host *h);

/** InspectUpdateStatus: the device's facts and the attempt (attempt_id 0: the latest) in
 * out. 0 or a status or a local result. @param h the host @param attempt_id the attempt,
 * 0 for the latest @param out receives the status @return 0, a status of the device, or a
 * local result */
int32_t tpp_updates_host_inspect(tpp_updates_host *h, uint32_t attempt_id,
                                 tpp_updates_status *out);
/** OfferUpdate with the 108-byte body, the key id, the 64-byte signature and a hint of
 * the chunk size (0: none). out has the decision, the reason, the state, the offset and
 * the chunk size. @param h the host @param attempt_id the attempt @param body the
 * 108-byte manifest body @param key_id the key id @param sig the 64-byte signature
 * @param preferred_chunk a hint of the chunk size, 0 for none @param out receives the
 * reply
 * @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_host_offer(tpp_updates_host *h, uint32_t attempt_id,
                               const uint8_t *body, uint32_t key_id, const uint8_t *sig,
                               uint32_t preferred_chunk, tpp_updates_reply *out);
/** ApplyUpdate; reboot_delay_ms 0 leaves the device's default. out has the decision, the
 * reason and the state. ACCEPTED and ALREADY_ACCEPTED leave the state READY: the device
 * reads the slot back in its polls and the outcome (SWITCHING, then TRIAL, or FAILED)
 * comes by status or event, so a caller waits on those and repeats the call after a
 * restart of the device. @param h the host @param attempt_id the attempt
 * @param reboot_delay_ms the wait before the restart, 0 for the device's default
 * @param out receives the reply @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_host_apply(tpp_updates_host *h, uint32_t attempt_id,
                               uint32_t reboot_delay_ms, tpp_updates_reply *out);
/** ConfirmUpdate; *state is the state of the attempt in the reply. @param h the host
 * @param attempt_id the attempt @param state receives the state of the attempt @return
 * TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_host_confirm(tpp_updates_host *h, uint32_t attempt_id,
                                 uint32_t *state);
/** RevertUpdate; *state is the state of the attempt in the reply. @param h the host
 * @param attempt_id the attempt @param state receives the state of the attempt @return
 * TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_host_revert(tpp_updates_host *h, uint32_t attempt_id,
                                uint32_t *state);
/** CancelUpdate; *state is the state of the attempt in the reply. @param h the host
 * @param attempt_id the attempt @param state receives the state of the attempt @return
 * TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_host_cancel(tpp_updates_host *h, uint32_t attempt_id,
                                uint32_t *state);
/** ReplayUpdateAttempts: up to cap records of the device's history, newest first, in out;
 * *count is how many arrived. The server stream ends with the call. @param h the host
 * @param max_count the most records to ask for @param out receives the records @param cap
 * the size of out @param count receives how many arrived @return TPP_UPDATES_OK, or an
 * error code as above */
int32_t tpp_updates_host_history(tpp_updates_host *h, uint32_t max_count,
                                 tpp_updates_record *out, uint32_t cap, uint32_t *count);

/** UploadImage: opens the call (one at a time). The first item names the attempt, so
 * nothing reaches the device until tpp_updates_host_upload_put. OK, or a local result.
 * @param h the host @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_host_upload_open(tpp_updates_host *h);
/** One chunk of the open call, at offset, without waiting: OK, WOULD_BLOCK when the
 * device has given no credit (step the io and ask again), NOT_FOUND when the call is over
 * (see upload_poll). @param h the host @param attempt_id the attempt @param offset the
 * offset of the chunk @param data the chunk @param len its length @return TPP_UPDATES_OK,
 * or an error code as above */
int32_t tpp_updates_host_upload_put(tpp_updates_host *h, uint32_t attempt_id,
                                    uint32_t offset, const uint8_t *data, uint32_t len);
/** Closes the request stream of the call (END): the device then answers with its stored
 * offset. @param h the host @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_host_upload_end(tpp_updates_host *h);
/** Asks Link to cancel the open call (CANCEL): it ends here at once, and the device keeps
 * the stored offset. @param h the host @return TPP_UPDATES_OK, or an error code as above
 */
int32_t tpp_updates_host_upload_cancel(tpp_updates_host *h);
/** 1 when the call has ended (reply, status or cancel) and fills out, 0 while it runs, -1
 * when no call was opened. The call is then free for the next
 * tpp_updates_host_upload_open. @param h the host @param out receives the reply when the
 * call has ended @return 1 when the call has ended, 0 while it runs, -1 when no call was
 * opened */
int32_t tpp_updates_host_upload_poll(tpp_updates_host *h,
                                     tpp_updates_host_upload_reply *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_HOST_H_ */
