// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/host/segment.c One UploadImage call of the run: the chunks from the
 * device's offset, as the credit allows, then END and the reply (transfer.md section 1).
 * @ingroup updates_host */
#include <string.h>

#include "runp.h"

/** Gives one chunk from offset off. @param c the run @param off the offset @param sent_to
 * set to the end of the chunk when it went out @return 1 when it went out, 0 when the
 * device has given no credit yet, -1 when the call is over or the image cannot be read */
static int send_chunk(run_ctx *c, uint32_t off, uint32_t *sent_to) {
    uint8_t buf[240];
    const uint32_t left = c->cfg->image.size - off, n = left < c->chunk ? left : c->chunk;
    int32_t rc;
    if (c->cfg->image.read(c->cfg->image.user, off, buf, n) != 0) {
        return -1;
    }
    rc = tpp_updates_host_upload_put(c->h, c->rec->attempt_id, off, buf, n);
    if (rc == TPP_UPDATES_E_WOULD_BLOCK) {
        return 0;
    }
    if (rc != 0) {
        return -1;
    }
    if (c->rec->first_byte_ms == 0u) {
        c->rec->first_byte_ms = run_time(c);
    }
    c->rec->bytes_sent += n, c->seg_sent++, *sent_to = off + n;
    return 1;
}

void run_segment(run_ctx *c, uint32_t offset) {
    tpp_updates_host_upload_reply up;
    uint32_t off = offset, sent_to = offset;
    const uint64_t end =
        c->h->now + (c->cfg->segment_ms != 0u ? c->cfg->segment_ms : 120000u);
    int ended = 0, closed = 0;
    c->seg_start = offset, c->seg_sent = 0u;
    if (c->high_sent > offset) {
        c->rec->resends += c->high_sent - offset; /* sent before, sent again */
    }
    if (tpp_updates_host_upload_open(c->h) != 0) {
        return;
    }
    c->rec->segments++;
    while (!ended) {
        int moved = 1;
        while (off < c->cfg->image.size &&
               moved > 0) { /* as many chunks as the credit allows */
            moved = send_chunk(c, off, &sent_to);
            if (moved > 0) {
                off = sent_to;
            }
        }
        if (moved < 0) {
            break;
        }
        if (off >= c->cfg->image.size && !closed) {
            closed = tpp_updates_host_upload_end(c->h) == 0;
        }
        if (c->h->io.step(c->h->io.user, &c->h->now) != TPP_UPDATES_OK) {
            break;
        }
        ended = tpp_updates_host_upload_poll(c->h, &up) == 1;
        if (!ended && c->h->now > end) { /* the call outlived its limit: Link's CANCEL
                                            ends it here; the device keeps what it has */
            (void)tpp_updates_host_upload_cancel(c->h);
            run_error(c, TPP_UPDATES_CALL_UPLOAD, TPP_UPDATES_HOST_DEADLINE_EXCEEDED);
            ended = tpp_updates_host_upload_poll(c->h, &up) == 1;
            break;
        }
    }
    if (!ended && tpp_updates_host_upload_poll(c->h, &up) !=
                      1) { /* the loop was left with the call open: end it */
        (void)tpp_updates_host_upload_cancel(c->h);
        (void)tpp_updates_host_upload_poll(c->h, &up);
        return;
    }
    if (sent_to > c->high_sent) {
        c->high_sent = sent_to;
    }
    if (up.status != 0) {
        run_error(c, TPP_UPDATES_CALL_UPLOAD, up.status);
    } else if (up.reason == TPP_UPDATES_REASON_BUSY ||
               up.reason == TPP_UPDATES_REASON_BATTERY_LOW) {
        (void)run_pause(c, up.retry_after_s != 0u && up.retry_after_s < 30u
                               ? up.retry_after_s * 1000u
                               : 2000u);
    }
    if (up.status == 0) {
        c->rec->last_byte_ms = run_time(c);
    }
}
