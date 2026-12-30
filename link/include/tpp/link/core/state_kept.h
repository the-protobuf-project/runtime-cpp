// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/core/state_kept.h
 * The configuration that one link keeps after tpp_link_init: the first member of struct
 * tpp_link (state.h, which includes this header), with its most read fields first.
 * @ingroup link_abi */
#ifndef TPP_LINK_CORE_STATE_KEPT_H_
#define TPP_LINK_CORE_STATE_KEPT_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/limits.h"
#include "tpp/link/core/options.h"

/** The configuration kept after init (once): 64 bytes on 32 bits, 72 with streaming (the
 * two item handlers). Zero fields are already replaced by defaults, except the timers. */
typedef struct tpp_link_kept {
    /** @{ */ uint8_t transport_flags, channels, rx_slots, tx_slots, max_calls,
        frag_window;
    /**< first: the most read, so that their offsets are short */      /** @} */
    /** @{ */ uint8_t retries, codecs_len; /**< retries 0 = default */ /** @} */
    /// the digest of the first k names for each k, or NULL (then names_digest only)
    const uint32_t *names_prefix_digests;
    /// passed to every callback
    void *user;
    /// the application's on_message (tpp_link_config)
    int32_t (*on_message)(void *user, const tpp_link_message *m);
    /// the application's on_request
    int32_t (*on_request)(void *user, const tpp_link_request *r);
    /// the application's on_event
    void (*on_event)(void *user, const tpp_link_event *e);
    /// the application's nonce source
    uint32_t (*nonce)(void *user);
    /** @{ */ uint32_t names_digest, schema_digest, setup_timeout_ms;
    /**< the digests of the names table and of the schema, and the setup timeout in ms */ /** @} */
    /** @{ */ uint16_t max_packet, max_message, names_count; /**< this side's largest packet and largest message, and the length of its names table */ /** @} */
    /** @{ */ uint16_t ack_timeout_ms, reassembly_timeout_ms;
    /**< 0 = default, resolved when the peer's RELIABLE bit is known */ /** @} */
    /// the codec ids this side offers, codecs_len of them
    uint8_t codecs[TPP_LINK_MAX_CODECS];
    /** @{ */ uint8_t stream_window, spare; /**< stream_window: own W, 0..TPP_LINK_STREAM_WINDOW_MAX (always 0 without streaming) */ /** @} */
#if TPP_LINK_STREAMING
    /// an ITEM at the callee
    int32_t (*on_item)(void *user, const tpp_link_item *it);
    /// an RITEM at the caller
    int32_t (*on_ritem)(void *user, const tpp_link_item *it);
#endif
    TPP_LINK_KEPT_TRACE /* call tracing, 28 bytes (options.h); tracing.md section 3
                           budgeted 16, see the note tracing/c-02 */
} tpp_link_kept;

#endif /* TPP_LINK_CORE_STATE_KEPT_H_ */
