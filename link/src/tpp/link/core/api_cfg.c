// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/api_cfg.c
 * Implemented: the checks every entry point makes, the validation of a configuration and
 * the arithmetic of the block layout.
 * @ingroup link_core */
#include "tpp/link/core/api.h"

#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/io/schedule/timers.h"
#include "tpp/link/core/events/trace.h"
#include "tpp/link/frame/cobs.h"

/** Transport fact bits this version knows. */
#define KNOWN_FLAGS                                                      \
    (TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED | \
     TPP_LINK_T_RELIABLE)

int32_t tpp_link_head_check(uint32_t struct_size, uint32_t abi_version,
                            uint32_t min_size) {
    if ((abi_version >> 16) != (TPP_LINK_ABI_VERSION >> 16) || struct_size < min_size) {
        return TPP_LINK_E_ABI_MISMATCH;
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_api_enter(tpp_link *l, uint64_t now_ms, uint32_t in_callback_ok) {
    if (l == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
#if TPP_LINK_TRACE
    if ((l->kept.trace_flags & TPP_LINK_TRF_IN_HOOK) !=
        0u) { /* a trace hook runs at a point that no callback sees: nothing re-enters,
                 not even what a callback may call (docs/tracing-hooks.md rule 2) */
        return TPP_LINK_E_BAD_STATE;
    }
#endif
    if (tpp_link_is_dead(
            l)) { /* after tpp_link_deinit: nothing is written into the block */
        return TPP_LINK_E_BAD_STATE;
    }
    if ((l->session.flags & TPP_LINK_SF_IN_CALLBACK) != 0u && in_callback_ok == 0u) {
        return TPP_LINK_E_BAD_STATE;
    }
    tpp_link_time_set(l, now_ms);
    if ((l->session.flags & TPP_LINK_SF_IN_CALLBACK) ==
        0u) { /* from inside a callback the entry point only queues (api.md section 4,
                 rule 5) */
        (void)tpp_link_timers_run(
            l); /* every entry point first runs the timers that are due at its now_ms
                   (spec.md section 1): the one place */
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_cfg_mtu(const tpp_link_kept *k, uint32_t mtu) {
    uint32_t least = (uint32_t)TPP_LINK_MIN_PACKET;
    if (tpp_link_cfg_crc(k) != 0 && tpp_link_cfg_stream(k) == 0) {
        least += (uint32_t)
            TPP_LINK_CRC_BYTES; /* a datagram unit holds the packet and the trailer */
    }
    return (mtu >= least && mtu <= (uint32_t)TPP_LINK_MAX_PACKET)
               ? TPP_LINK_OK
               : TPP_LINK_E_INVALID_ARGUMENT;
}

uint32_t tpp_link_cfg_wire_size(const tpp_link_kept *k, uint32_t mtu) {
    uint32_t n;
    if (tpp_link_cfg_stream(k) == 0) {
        return mtu;
    }
    n = mtu + (tpp_link_cfg_crc(k) != 0 ? (uint32_t)TPP_LINK_CRC_BYTES : 0u);
    return 1u + tpp_link_cobs_fmax(n) + 1u; /* the extra 00, the frame, the delimiter */
}

uint32_t tpp_link_cfg_frame_cap(const tpp_link_kept *k) {
    if (tpp_link_cfg_stream(k) == 0) {
        return 0u;
    }
    return tpp_link_cobs_fmax(
        (uint32_t)k->max_packet +
        (tpp_link_cfg_crc(k) != 0 ? (uint32_t)TPP_LINK_CRC_BYTES : 0u));
}

uint32_t tpp_link_cfg_block_size(const tpp_link_kept *k) {
    /* no overflow: the offsets are below 2^16, the pools below 2 x 255 x 65535 */
    return tpp_link_off_bufs(k) + 2u * (uint32_t)TPP_LINK_CH0_BYTES +
           ((uint32_t)k->rx_slots + (uint32_t)k->tx_slots) * (uint32_t)k->max_message +
           tpp_link_cfg_frame_cap(k);
}

/** A zero field means its default; a field above max is an error. @param value the
 * caller's value @param dflt the default @param max the largest value allowed @param out
 * receives the value @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT */
static int32_t take(uint32_t value, uint32_t dflt, uint32_t max, uint32_t *out) {
    uint32_t v = value == 0u ? dflt : value;
    if (v > max) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *out = v;
    return TPP_LINK_OK;
}

/** Validates the sizes and counts of cfg into k; separate from the pointers so that each
 * function stays short. @param cfg the caller's configuration @param k receives the sizes
 * and counts @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT */
static int32_t check_sizes(const tpp_link_config *cfg, tpp_link_kept *k) {
    uint32_t channels, message, rx, tx, calls, window, setup;
    if (take(cfg->channels, (uint32_t)TPP_LINK_DEF_CHANNELS,
             (uint32_t)TPP_LINK_MAX_CHANNELS, &channels) != TPP_LINK_OK ||
        take(cfg->max_message, (uint32_t)TPP_LINK_DEF_MESSAGE,
             (uint32_t)TPP_LINK_MAX_MESSAGE, &message) != TPP_LINK_OK ||
        take(cfg->rx_slots, (uint32_t)TPP_LINK_DEF_SLOTS, (uint32_t)TPP_LINK_MAX_SLOTS,
             &rx) != TPP_LINK_OK ||
        take(cfg->tx_slots, (uint32_t)TPP_LINK_DEF_SLOTS, (uint32_t)TPP_LINK_MAX_SLOTS,
             &tx) != TPP_LINK_OK ||
        take(cfg->max_calls, (uint32_t)TPP_LINK_DEF_CALLS, (uint32_t)TPP_LINK_MAX_CALLS,
             &calls) != TPP_LINK_OK ||
        take(cfg->frag_window, (uint32_t)TPP_LINK_DEF_FRAG_WINDOW, 255u, &window) !=
            TPP_LINK_OK ||
        take(cfg->setup_timeout_ms, (uint32_t)TPP_LINK_DEF_SETUP_MS, 0x7FFFFFFFu,
             &setup) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (cfg->max_packet < (uint32_t)TPP_LINK_MIN_PACKET ||
        cfg->max_packet > (uint32_t)TPP_LINK_MAX_PACKET ||
        cfg->names_count > (uint32_t)TPP_LINK_MAX_NAMES || cfg->ack_timeout_ms > 65535u ||
        cfg->retries > 255u || cfg->reassembly_timeout_ms > 65535u ||
        (cfg->transport_flags & ~(uint32_t)KNOWN_FLAGS) != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    k->channels = (uint8_t)channels;
    k->max_message = (uint16_t)message;
    k->rx_slots = (uint8_t)rx;
    k->tx_slots = (uint8_t)tx;
    k->max_calls = (uint8_t)calls;
    k->frag_window = (uint8_t)window;
    k->setup_timeout_ms = setup;
    k->max_packet = (uint16_t)cfg->max_packet;
    k->names_count = (uint16_t)cfg->names_count;
    k->ack_timeout_ms = (uint16_t)cfg->ack_timeout_ms;
    k->retries = (uint8_t)cfg->retries;
    k->reassembly_timeout_ms = (uint16_t)cfg->reassembly_timeout_ms;
    /* RELIABLE is kept only together with ORDERED: the HELLO bit 0 is "reliable AND
       ordered" (spec.md section 3.4), and that bit of both sides decides progress ACKs,
       the window and the ack timeout (4.2, 6.5). The CRC trailer reads integrity and
       ordered, never reliable (4.2). */
    k->transport_flags =
        (uint8_t)(((cfg->transport_flags & TPP_LINK_T_ORDERED) != 0u)
                      ? cfg->transport_flags
                      : (cfg->transport_flags & ~(uint32_t)TPP_LINK_T_RELIABLE));
    return TPP_LINK_OK;
}

/** The fields ABI 1.1 appended, read only when the struct of the caller covers them:
 * stream_window (0..the build's maximum), reserved2 (zero) and the item handlers.
 * @param cfg the caller's configuration @param out receives the fields @return
 * TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT */
static int32_t check_stream(const tpp_link_config *cfg, tpp_link_kept *out) {
    if (TPP_LINK_HAS(cfg, tpp_link_config, reserved2) &&
        (TPP_LINK_STREAM_WINDOW_MAX == 0
             ? (cfg->reserved2 | cfg->stream_window) != 0u
             : (cfg->reserved2 != 0u ||
                cfg->stream_window > (uint32_t)TPP_LINK_STREAM_WINDOW_MAX))) {
        return TPP_LINK_E_INVALID_ARGUMENT; /* above the maximum is rejected, and the
                                               maximum is 0 in a build without streaming
                                               (spec.md section 3.4) */
    }
    if (TPP_LINK_STREAMING && TPP_LINK_HAS(cfg, tpp_link_config, reserved2)) {
        out->stream_window =
            (uint8_t)cfg->stream_window; /* without streaming only 0 passed the check, and
                                            out is zeroed */
    }
#if TPP_LINK_STREAMING
    if (TPP_LINK_HAS(cfg, tpp_link_config, on_ritem)) {
        out->on_item = cfg->on_item;
        out->on_ritem = cfg->on_ritem;
    }
#endif
    return TPP_LINK_OK;
}

#if TPP_LINK_TRACE
/** The fields ABI 1.4 appended, read only when the struct of the caller covers them: the
 * hook, its context and the mask (the groups that exist), reserved3 (zero). @param cfg
 * the caller's configuration @param out receives the fields @return TPP_LINK_OK, or
 * TPP_LINK_E_INVALID_ARGUMENT */
static int32_t check_trace(const tpp_link_config *cfg, tpp_link_kept *out) {
    if (!TPP_LINK_HAS(cfg, tpp_link_config, reserved3)) {
        return TPP_LINK_OK;
    }
    if (cfg->reserved3 != 0u || (cfg->trace_mask & ~(uint32_t)TPP_LINK_TRACE_ALL) != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    out->on_trace = cfg->on_trace;
    out->trace_user = cfg->trace_user;
    out->trace_mask = (uint8_t)cfg->trace_mask;
    return TPP_LINK_OK;
}
#endif

int32_t tpp_link_cfg_check(const tpp_link_config *cfg, tpp_link_kept *out,
                           uint32_t *mtu) {
    int32_t rc;
    if (cfg == NULL || out == NULL || mtu == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    rc = tpp_link_head_check(cfg->struct_size, cfg->abi_version,
                             (uint32_t)TPP_LINK_CONFIG_SIZE_1_0);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (cfg->reserved != 0u || cfg->codecs == NULL || cfg->codecs_len < 1u ||
        cfg->codecs_len > (uint32_t)TPP_LINK_MAX_CODECS) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof *out);
    rc = check_sizes(cfg, out);
    if (rc == TPP_LINK_OK && TPP_LINK_STREAM == 0 &&
        (cfg->transport_flags & TPP_LINK_T_BOUNDARIES) == 0u) {
        return TPP_LINK_E_UNSUPPORTED; /* a stream binding, with the stream code built
                                          out: not specified, see TPP_LINK_STREAM in
                                          state.h */
    }
    if (rc == TPP_LINK_OK) {
        rc = check_stream(cfg, out);
    }
#if TPP_LINK_TRACE
    if (rc == TPP_LINK_OK) {
        rc = check_trace(cfg, out);
    }
#endif
    if (rc != TPP_LINK_OK || tpp_link_cfg_mtu(out, cfg->mtu) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    out->names_prefix_digests = cfg->names_prefix_digests;
    out->user = cfg->user;
    out->on_message = cfg->on_message;
    out->on_request = cfg->on_request;
    out->on_event = cfg->on_event;
    out->nonce = cfg->nonce;
    out->names_digest = cfg->names_digest;
    out->schema_digest = cfg->schema_digest;
    out->codecs_len = (uint8_t)cfg->codecs_len;
    memcpy(out->codecs, cfg->codecs, cfg->codecs_len);
    *mtu = cfg->mtu;
    return TPP_LINK_OK;
}
