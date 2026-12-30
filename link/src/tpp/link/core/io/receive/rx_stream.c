// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/receive/rx_stream.c
 * The stream binding of the receive pipeline (spec.md section 4.4): a chunk of bytes goes
 * byte by byte through the frame splitter, and each frame is COBS-decoded in place and
 * handed on as one unit. Left out (a stub that is never called) when the build option
 * TPP_LINK_STREAM is 0.
 * @ingroup link_receive */
#include "tpp/link/core/io/receive/receive.h"

#include "tpp/link/core/api.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/frame/cobs.h"

#if TPP_LINK_STREAM

/** A complete frame of the frame buffer: decode it in place and hand the unit on. COBS
 * error: drop; nothing left: an empty frame. @param l the link @param buf the frame
 * buffer */
static void take_frame(tpp_link *l, uint8_t *buf) {
    uint32_t n = 0u;
    uint32_t len = l->decoder.frame_len;
    if (tpp_link_cobs_decode(buf, len, buf, len, &n) != TPP_LINK_OK) {
        tpp_link_cnt_inc(l, TPP_LINK_C_COBS);
    } else {
        (void)tpp_link_rx_unit(l, buf,
                               n); /* n = 0 is the empty unit of section 3.5 step 1 */
    }
}

void tpp_link_rx_feed(tpp_link *l, const uint8_t *data, uint32_t len) {
    uint8_t *buf = tpp_link_frame_buf(l);
    uint32_t fmax = tpp_link_cfg_frame_cap(&l->kept);
    uint32_t i;
    for (i = 0u; i < len; i++) {
        uint32_t result = (uint32_t)TPP_LINK_STREAM_MORE;
        if (tpp_link_cobs_stream_push(&l->decoder, buf, fmax, data[i], &result) !=
            TPP_LINK_OK) {
            return;
        }
        if (result == (uint32_t)TPP_LINK_STREAM_EMPTY) {
            tpp_link_cnt_inc(l, TPP_LINK_C_EMPTY_FRAME);
        } else if (result == (uint32_t)TPP_LINK_STREAM_TOO_LONG) {
            tpp_link_cnt_inc(l, TPP_LINK_C_FRAME_TOO_LONG);
        } else if (result == (uint32_t)TPP_LINK_STREAM_FRAME) {
            take_frame(l, buf);
            (void)tpp_link_rx_settle(
                l); /* a loss asked for by this unit comes before the next frame */
        }
    }
}

#else

void tpp_link_rx_feed(tpp_link *l, const uint8_t *data, uint32_t len) {
    TPP_LINK_UNUSED(l); /* no link is a stream link (tpp_link_cfg_check refuses it), so
                           tpp_link_rx_input never gets here */
    TPP_LINK_UNUSED(data);
    TPP_LINK_UNUSED(len);
}

#endif /* TPP_LINK_STREAM */
