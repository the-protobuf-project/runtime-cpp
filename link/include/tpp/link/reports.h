// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/reports.h
 * The structs that the link fills when asked (api.md section 3): the peer and session
 * facts of tpp_link_get_peer_info and the event counters of tpp_link_get_counters. They
 * follow the rules of tpp/link/types.h, which includes this header.
 * @ingroup link_abi */
#ifndef TPP_LINK_LINK_REPORTS_H_
#define TPP_LINK_LINK_REPORTS_H_

#include <stdint.h>

#include "tpp/link/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What tpp_link_get_peer_info reports about the session and the peer. */
typedef struct tpp_link_peer_info {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< the caller's sizeof on input, the bytes filled on output */ /** @} */
    /** @{ */ uint32_t state, version;
    /**< TPP_LINK_STATE_*; agreed link version (0 if none) */ /** @} */
    /** @{ */ uint32_t peer_max_packet, peer_max_message, peer_frag_window;
    /**< the peer's largest packet, largest message and fragment window, from its HELLO */ /** @} */
    /// usable ids are 32..31+agreed_names; 0 when the names differ
    uint32_t agreed_names;
    /// 1 when the schema digests are equal
    uint32_t schemas_equal;
    /** @{ */ int32_t tx_codec, rx_codec;
    /**< codec id used in each direction, -1 for none */ /** @} */
    /// zero; keeps the count of uint32_t members even
    uint32_t reserved;
    /* appended in ABI 1.1; a caller whose struct_size ends before a field does not get it
     */
    /// the peer's W of spec.md section 3.4 (0 = it has no streaming); 0 until its HELLO
    /// was seen, and always 0 in a build without streaming
    uint32_t stream_window;
    uint32_t reserved2; /**< zero; keeps the count of uint32_t members even */
} tpp_link_peer_info;

/** Event counts (spec.md section 3.6); uint32_t, wrap around, never reset by Link. */
typedef struct tpp_link_counters {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< the caller's sizeof on input, the bytes filled on output */ /** @} */
    /** @{ */ uint32_t packets_in, packets_out, retransmits, sessions_opened,
        sessions_lost;
    /**< packets taken and sent, retransmissions, sessions opened and lost */ /** @} */
    /** @{ */ uint32_t would_block, calls_expired, handler_bad_result;
    /**< sends answered WOULD_BLOCK, calls ended by their deadline, handler results that
     * were not a status */ /** @} */
    /** @{ */ /** One counter per drop reason of spec.md section 3.6, in that order: */
    uint32_t drop_bad_format, drop_bad_type, drop_reserved_flag, drop_truncated,
        drop_bad_varint, drop_bad_fragment;
    uint32_t drop_bad_hello, drop_crc, drop_cobs, drop_frame_too_long, drop_empty_frame,
        drop_oversize, drop_not_established;
    uint32_t drop_stale_seq, drop_gap, drop_no_slot, drop_no_channel,
        drop_unsolicited_ack, drop_bad_ack, drop_protocol; /** @} */
    /** @{ */ /** A refused message, counted whether or not an ACK was sent: */
    uint32_t refused_not_open, refused_unknown_id, refused_unsupported,
        refused_no_handler; /** @} */
    /** @{ */ uint32_t refused_malformed, refused_too_large, refused_busy;
    /**< refused because malformed, too large for the buffers, or busy */ /** @} */
    uint32_t reserved; /**< zero; keeps the count of uint32_t members even */
} tpp_link_counters;

TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_peer_info) == 56,
                       "peer_info is 56 bytes on every target (48 in ABI 1.0)");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_counters) == 152,
                       "counters is 152 bytes on every target");

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_LINK_REPORTS_H_ */
