// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/host/runp.h The private state of the update procedure (run.h) and what
 * its source files share. Not a public interface. @ingroup updates_host */
#ifndef TPP_UPDATES_HOST_RUNP_H_
#define TPP_UPDATES_HOST_RUNP_H_

#include "hostp.h"
#include "tpp/updates/run.h"

/** What a run holds besides the record: the configuration, the host and the counters of
 * the loop. */
typedef struct run_ctx {
    tpp_updates_host *h;        /**< the host */
    const tpp_updates_run *cfg; /**< what was asked */
    tpp_updates_attempt *rec;   /**< the record of the attempt */
    uint64_t t0;                /**< the clock at the start of the run */
    uint32_t chunk;             /**< the chunk size in use */
    /// segments in a row that sent a chunk and gained no byte
    uint32_t stalled;
    uint32_t high_sent; /**< the highest offset that a chunk reached */
    /** @{ */ uint32_t seg_start, seg_sent;
    /**< the device's offset when the segment began, and the chunks that it sent */ /** @}
                                                                                     */
    uint32_t calls0; /**< the calls of the host when the run began */
    uint32_t fails;  /**< reads of the status in a row that failed */
} run_ctx;

/** The time of the record: the wall clock of the application, or the clock of the io.
 * @param c the run @return the time in milliseconds */
uint64_t run_time(const run_ctx *c);
/** Gives the record to the sink and stamps the time of the last event. @param c the run
 */
void run_emit(run_ctx *c);
/** Adds a link error to the record (the call, its status) and emits. @param c the run
 * @param call a tpp_updates_call @param status its status */
void run_error(run_ctx *c, uint32_t call, int32_t status);
/** Ends the run with an outcome and a reason; stamps ended_ms and emits. @param c the run
 * @param outcome a tpp_updates_outcome @param reason the reason */
void run_end(run_ctx *c, uint32_t outcome, uint32_t reason);
/** Steps the io for ms of its clock. @param c the run @param ms how long @return OK, or
 * the result of the io that ended it */
int32_t run_pause(run_ctx *c, uint32_t ms);
/** Waits until the link is open (limit connect_ms). @param c the run @return 1 when it is
 * open, else 0 and the run has ended with the outcome UNREACHABLE */
int run_open(run_ctx *c);
/** Takes what a status says into the record. @param c the run @param st the status
 * @return 1 when the state or the reason changed, else 0 */
int run_read(run_ctx *c, const tpp_updates_status *st);
/** One UploadImage call from the device's offset (segment.c); the record is updated.
 * @param c the run @param offset where the device continues */
void run_segment(run_ctx *c, uint32_t offset);

#endif /* TPP_UPDATES_HOST_RUNP_H_ */
