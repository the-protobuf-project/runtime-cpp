// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/service/service_test.c The service glue over the rig: a scripted caller
 * (the host's own calls, one by one) against the device service of the fake device.
 * @ingroup updates_service */
#include <stdio.h>
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/rig/rig.h"

static rig R;

/** Opens the rig, with the core run every period ms (0: at each step); 1 when it opened.
 */
static int setup(uint32_t period) {
    const int rc = (fprintf(stderr, "service %u host %u\n", tpp_updates_service_size(),
                            tpp_updates_host_size()),
                    0) +
                   rig_open(&R, 1u, 4096u, 8192u, 2u, RIG_UNIT);
    if (rc != 0) {
        return fprintf(stderr, "rig_open: %d\n", rc), 0;
    }
    R.core_period = period;
    return rig_wait_open(&R, 5000u);
}

/* One chunk of the open call: asks again after each step until the device has given
 * credit (WOULD_BLOCK), at most 3000 steps. */
static int32_t put_wait(uint32_t off, uint32_t n) {
    int32_t rc = TPP_UPDATES_E_WOULD_BLOCK;
    for (int i = 0; i < 3000 && rc != 0; i++) {
        rc = tpp_updates_host_upload_put(R.hs, R.s.attempt, off, R.s.new_img + off, n);
        if (rc != 0) {
            (void)rig_step(&R, &R.now);
        }
    }
    return rc;
}

/** Offers the rig's signed manifest from the host. */
static int32_t offer(tpp_updates_reply *rp) {
    return tpp_updates_host_offer(R.hs, R.s.attempt, R.s.body, FAKE_KEY_ID, R.s.sig, 0u,
                                  rp);
}

/* Sends the image from off with the calls of the host; the number of the chunks at once
 * is what the credit allows. 0, or the status that ended the call early. */
static int32_t send_from(uint32_t off, uint32_t repeat_first,
                         tpp_updates_host_upload_reply *up) {
    uint32_t sent = off;
    int ended = 0, put_end = 0, guard = 0;
    uint64_t now = R.now;
    CHECK(tpp_updates_host_upload_open(R.hs) == 0);
    while (!ended && guard++ < 200000) {
        const uint32_t n = R.s.new_size - sent < 192u ? R.s.new_size - sent : 192u;
        if (sent < R.s.new_size) {
            const int32_t rc = tpp_updates_host_upload_put(R.hs, R.s.attempt, sent,
                                                           R.s.new_img + sent, n);
            if (rc == 0) {
                if (repeat_first != 0u && sent == off) {
                    CHECK(put_wait(sent, n) == 0),
                        repeat_first = 0u; /* the same chunk again */
                }
                sent += n;
            }
        } else if (!put_end) {
            put_end = tpp_updates_host_upload_end(R.hs) == 0;
        }
        (void)rig_step(&R, &now);
        ended = tpp_updates_host_upload_poll(R.hs, up) == 1;
    }
    return ended ? up->status : -99;
}

/** Inspect, offer (and its repeats), upload, apply and confirm over the service, as the
 * protocol says. */
static void run_basic(void) {
    tpp_updates_status st;
    tpp_updates_reply rp;
    tpp_updates_host_upload_reply up;
    uint8_t other[108];
    tpp_updates_record hist[4];
    uint32_t count = 0u, state = 0u;
    CHECK(setup(0u));
    memset(&st, 0, sizeof st);
    CHECK(tpp_updates_host_inspect(R.hs, 0u, &st) == 0 &&
          st.state == TPP_UPDATES_STATE_IDLE && st.max_chunk == 192u &&
          (st.capabilities & 1u) != 0u && st.slot_capacity == 32768u);
    CHECK(tpp_updates_host_confirm(R.hs, 999u, &state) ==
          TPP_UPDATES_HOST_NOT_FOUND); /* an attempt that the device does not know */
    CHECK(offer(&rp) == 0 && rp.decision == TPP_UPDATES_DECISION_ACCEPTED &&
          rp.offset == 0u && rp.chunk_size == 192u);
    CHECK(offer(&rp) == 0 &&
          rp.decision ==
              TPP_UPDATES_DECISION_ALREADY_ACCEPTED); /* service.md section 5: a repeat */
    memcpy(other, R.s.body, 108), other[20] ^= 1u;
    CHECK(
        tpp_updates_host_offer(R.hs, R.s.attempt, other, FAKE_KEY_ID, R.s.sig, 0u, &rp) ==
        TPP_UPDATES_HOST_ALREADY_EXISTS); /* the same id with another manifest: the status
                                           */
    CHECK(tpp_updates_host_upload_open(R.hs) == 0 &&
          put_wait(192u, 192u) == 0); /* a gap */
    for (int i = 0; i < 200 && tpp_updates_host_upload_poll(R.hs, &up) != 1; i++) {
        (void)rig_step(&R, &R.now);
    }
    CHECK(up.status == TPP_UPDATES_HOST_OUT_OF_RANGE);
    CHECK(send_from(0u, 1u, &up) == 0 &&
          up.state >= TPP_UPDATES_STATE_DOWNLOADING); /* a chunk sent twice: one write */
    CHECK(up.stored_offset == R.s.new_size);
    for (int i = 0; i < 400; i++) {
        (void)rig_step(&R, &R.now);
    }
    CHECK(tpp_updates_host_inspect(R.hs, 0u, &st) == 0 &&
          st.state == TPP_UPDATES_STATE_READY && st.offset == R.s.new_size);
    CHECK(tpp_updates_host_notes_get(R.hs).events >= 1u &&
          tpp_updates_host_notes_get(R.hs).event_state == TPP_UPDATES_STATE_READY);
    CHECK(tpp_updates_host_cancel(R.hs, R.s.attempt, &state) == 0 &&
          state == TPP_UPDATES_STATE_FAILED);
    CHECK(tpp_updates_host_history(R.hs, 4u, hist, 4u, &count) == 0 && count == 1u &&
          hist[0].attempt_id == R.s.attempt && hist[0].state == TPP_UPDATES_STATE_FAILED);
    CHECK(tpp_updates_host_history(R.hs, 0u, hist, 4u, &count) != 0);
    rig_close(&R);
}

/** A busy precheck is an answer with a retry time, not a fault; and a slow flash still
 * gets the whole image. */
static void run_refused_and_slow(void) {
    tpp_updates_reply rp;
    tpp_updates_host_upload_reply up;
    tpp_link_counters lc = {TPP_LINK_HEAD(tpp_link_counters)};
    CHECK(setup(50u)); /* a flash that takes 50 ms for a write */
    CHECK(offer(&rp) == 0 && rp.decision == TPP_UPDATES_DECISION_ACCEPTED);
    R.s.d.h.gate = TPP_UPDATES_GATE_BUSY,
    R.s.d.h.retry_after_s = 30u; /* the precheck is asked again at each UploadImage */
    CHECK(tpp_updates_host_upload_open(R.hs) == 0 && put_wait(0u, 192u) == 0);
    for (int i = 0; i < 400 && tpp_updates_host_upload_poll(R.hs, &up) != 1; i++) {
        (void)rig_step(&R, &R.now);
    }
    CHECK(up.status == 0 && up.reason == TPP_UPDATES_REASON_BUSY &&
          up.retry_after_s == 30u &&
          up.stored_offset == 0u); /* the precheck: an answer, not a fault */
    R.s.d.h.gate = TPP_UPDATES_GATE_OK;
    CHECK(send_from(0u, 0u, &up) == 0 && up.stored_offset == R.s.new_size);
    CHECK(R.now > 1000u + 40u * 50u); /* the writes set the pace: 43 chunks at 50 ms */
    CHECK(tpp_link_get_counters(tpp_link_conn_link(&R.dev.conn), &lc) == 0 &&
          lc.refused_busy == 0u); /* no BUSY at the Link level */
    CHECK(tpp_updates_host_notes_get(R.hs).progress >= 1u);
    rig_close(&R);
}

/** A cancelled upload still writes what was staged, and a new upload goes on from there.
 */
static void run_unavailable(void) {
    tpp_updates_reply rp;
    tpp_updates_host_upload_reply up;
    CHECK(setup(2000u)); /* the core runs every 2 s: chunks stay staged */
    CHECK(offer(&rp) == 0 && tpp_updates_host_upload_open(R.hs) == 0);
    CHECK(put_wait(0u, 192u) == 0 && put_wait(192u, 192u) == 0);
    CHECK(tpp_updates_host_upload_cancel(R.hs) ==
          0); /* the call ends, the staged chunks are still written */
    for (int i = 0; i < 3; i++) {
        (void)rig_step(&R, &R.now);
    }
    CHECK(tpp_updates_host_upload_poll(R.hs, &up) == 1 &&
          up.status == TPP_LINK_STATUS_CANCELLED);
    CHECK(tpp_updates_host_upload_open(R.hs) == 0);
    for (int i = 0; i < 100 && tpp_updates_host_upload_poll(R.hs, &up) != 1; i++) {
        (void)rig_step(&R, &R.now);
    }
    CHECK(up.status ==
          TPP_UPDATES_HOST_UNAVAILABLE); /* staged chunks remain: a pause at the REQUEST
                                            (service.md section 3) */
    for (int i = 0; i < 400; i++) {
        (void)rig_step(&R, &R.now); /* the writes are done */
    }
    CHECK(send_from(0u, 0u, &up) == 0 &&
          up.stored_offset == R.s.new_size); /* the next call resumes at the stored
                                                offset: the glue drops what is stored */
    rig_close(&R);
}

/** Runs the scenarios of the updates service; 0 when every check passes. */
int main(void) {
    run_basic();
    run_refused_and_slow();
    run_unavailable();
    printf("service: %u checks failed, %u in the scenarios\n", check_failures,
           scen_failures);
    return CHECK_RESULT("service_test") || scen_failures != 0u;
}
