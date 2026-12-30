// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/schedule/sched_stream.c
 * The stream binding of the send scheduler (spec.md section 4.4): the packet, with its
 * CRC trailer when the binding has one, is COBS-encoded forward from the tail of the unit
 * buffer into its head, then the 00 delimiter and, where section 4.4 asks for it, the
 * extra 00 in front. Left out (a stub that is never called) when the build option
 * TPP_LINK_STREAM is 0.
 * @ingroup link_schedule */
#include "tpp/link/core/io/schedule/scheduler.h"

#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/packet/packet.h"

#if TPP_LINK_STREAM

/** Canonical COBS (section 4.4) from in to out, forward byte by byte, so that out may
 * start below in as long as it never catches up with it; the unit buffer's slack (one
 * code byte per 254 and two more) keeps it behind. tpp_link_cobs_encode needs separate
 * buffers. @param in the content @param len the bytes at in @param out receives the frame
 * @return the encoded size */
static uint32_t cobs_forward(const uint8_t *in, uint32_t len, uint8_t *out) {
    uint32_t i = 0u;
    uint32_t o = 0u;
    for (;;) {
        uint32_t code_at = o++;
        uint32_t run = 0u;
        while (run < 254u && run < len - i && in[i + run] != 0u) {
            out[o++] = in[i + run];
            run++;
        }
        out[code_at] = (uint8_t)(run + 1u);
        i += run;
        if (run == 254u) {
            if (i == len) {
                break; /* no extra block after a full run at the end */
            }
        } else if (i < len) {
            i++; /* the zero that ended the run, even when it was the last byte (a final
                    block 01 follows) */
        } else {
            break;
        }
    }
    return o;
}

int32_t tpp_link_sched_stream(tpp_link *l, uint8_t *stage, uint32_t len, uint8_t *out,
                              uint32_t *out_len) {
    tpp_link_session *s = &l->session;
    uint32_t lead = ((s->flags2 & TPP_LINK_SF2_LEAD_ZERO) != 0u ||
                     tpp_link_time_since(tpp_link_now(l), s->frame_taken,
                                         (uint32_t)TPP_LINK_HELLO_GAP_MS))
                        ? 1u
                        : 0u;
    uint32_t e;
    if (lead != 0u) {
        out[0] = 0u;
    }
    e = cobs_forward(stage, len, out + lead);
    out[lead + e] = 0u;
    *out_len = lead + e + 1u;
    s->flags2 = (uint8_t)(s->flags2 & (uint8_t)~TPP_LINK_SF2_LEAD_ZERO);
    s->frame_taken = tpp_link_now(l);
    return TPP_LINK_OK;
}

#else

int32_t tpp_link_sched_stream(tpp_link *l, uint8_t *stage, uint32_t len, uint8_t *out,
                              uint32_t *out_len) {
    TPP_LINK_UNUSED(l); /* no link is a stream link (tpp_link_cfg_check refuses it), so
                           tpp_link_sched_frame never gets here */
    TPP_LINK_UNUSED(stage);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(out_len);
    return TPP_LINK_E_UNSUPPORTED;
}

#endif /* TPP_LINK_STREAM */
