// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/core/limits.h
 * Internal limits, defaults and state values shared by the core modules (spec.md sections 6.5, 6.6, 13 and 14).
 * In every state enum, 0 means free or idle: init zeroes the whole block, so a zeroed entry is an empty one.
 * @ingroup link_abi */
#ifndef TPP_LINK_CORE_LIMITS_H_
#define TPP_LINK_CORE_LIMITS_H_

/** Hard limits of the wire and of the state (spec.md sections 3, 6.5, 8.5 and 13). */
enum {
    TPP_LINK_MIN_PACKET = 20,           /**< smallest packet size */
    TPP_LINK_CRC_BYTES = 4,             /**< CRC trailer */
    TPP_LINK_MAX_PACKET = 65535,        /**< largest max_packet and mtu */
    TPP_LINK_MAX_MESSAGE = 65535,       /**< largest max_message */
    TPP_LINK_MAX_SLOTS = 255,           /**< largest rx_slots and tx_slots */
    TPP_LINK_MAX_CALLS = 255,           /**< largest max_calls */
    TPP_LINK_MAX_CODECS = 8,            /**< codecs_len */
    TPP_LINK_MAX_NAMES = 12256,         /**< names_count */
    TPP_LINK_MAX_DEADLINE_MS = 2097151, /**< call deadline */
    TPP_LINK_CH0_BYTES = 64,            /**< channel 0 message and its two buffers */
    TPP_LINK_PING_BYTES = 8,            /**< longest PING payload */
    TPP_LINK_BE_STALE = 16,             /**< best-effort stale window, fixed in v1 */
    TPP_LINK_MAX_SENDS = 9,             /**< first send and 8 BUSY resends */
    TPP_LINK_COUNTER_N = 35             /**< counters of spec.md section 13 */
};

/** Defaults for a zero config field and the timer constants (milliseconds) of spec.md section 6.5. */
enum {                                   /* NOLINT(performance-enum-size): C11 gives an enum no type */
    TPP_LINK_DEF_CHANNELS = 4,           /**< channels */
    TPP_LINK_DEF_MESSAGE = 1024,         /**< max_message */
    TPP_LINK_DEF_SLOTS = 2,              /**< rx_slots, tx_slots */
    TPP_LINK_DEF_CALLS = 4,              /**< max_calls */
    TPP_LINK_DEF_FRAG_WINDOW = 8,        /**< frag_window */
    TPP_LINK_DEF_ACK_MS = 400,           /**< ack_timeout_ms with progress ACKs */
    TPP_LINK_DEF_RETRIES = 5,            /**< retries with progress ACKs */
    TPP_LINK_DEF_ACK_MS_RELIABLE = 2000, /**< ack_timeout_ms when both sides are RELIABLE */
    TPP_LINK_DEF_RETRIES_RELIABLE = 2,   /**< retries when both sides are RELIABLE */
    TPP_LINK_CAP_ACK_MS = 3200,          /**< retransmission timeout cap with progress ACKs */
    TPP_LINK_CAP_ACK_MS_RELIABLE = 8000, /**< retransmission timeout cap when both are RELIABLE */
    TPP_LINK_DEF_REASSEMBLY_MS = 3000,   /**< reassembly_timeout_ms */
    TPP_LINK_DEF_SETUP_MS = 10000,       /**< setup_timeout_ms */
    TPP_LINK_BUSY_FIRST_MS = 100,        /**< first BUSY resend delay, doubled up to the cap */
    TPP_LINK_BUSY_CAP_MS = 3200,         /**< BUSY resend delay cap */
    TPP_LINK_HELLO_FIRST_MS = 500,       /**< HELLO repeat interval, doubled up to the cap */
    TPP_LINK_HELLO_CAP_MS = 4000,        /**< HELLO repeat interval cap */
    TPP_LINK_HELLO_GAP_MS = 100          /**< stray and session HELLO limit; also the idle gap of a stream frame */
};

/** Value of tpp_link_session.state after tpp_link_deinit (the public states are 0..3): every entry point answers BAD_STATE, and the state reads CLOSED. */
enum {
    TPP_LINK_STATE_DEAD = 0xFF /**< after tpp_link_deinit */
}; /* NOLINT(performance-enum-size): C11 gives an enum no type */

/** Bits of tpp_link_session.flags. */
enum {                                /* NOLINT(performance-enum-size): C11 gives an enum no type */
    TPP_LINK_SF_HELLO_PENDING = 0x01, /**< a HELLO is to be sent */
    TPP_LINK_SF_SETUP_ACKED = 0x02,   /**< my SETUP has final ACK OK */
    TPP_LINK_SF_SETUP_RCVD = 0x04,    /**< the peer's SETUP was processed OK: receive-ready */
    TPP_LINK_SF_SETUP_REFUSED = 0x08, /**< a SETUP was refused (either direction) */
    TPP_LINK_SF_CLOSE_PENDING = 0x10, /**< a local CLOSE is queued */
    TPP_LINK_SF_NAMES_OK = 0x20,      /**< the name tables agree (agreed count above 0) */
    TPP_LINK_SF_SCHEMA_OK = 0x40,     /**< the schema digests are equal */
    TPP_LINK_SF_IN_CALLBACK = 0x80    /**< an application callback is running */
};

/** Bits of tpp_link_session.flags2. */
enum {                                 /* NOLINT(performance-enum-size): C11 gives an enum no type */
    TPP_LINK_SF2_PEER_RELIABLE = 0x01, /**< the peer's HELLO had RELIABLE */
    TPP_LINK_SF2_TRANSPORT_UP = 0x02,  /**< the application reported transport up */
    TPP_LINK_SF2_ABSENT_ACK = 0x04,    /**< the global answer for an absent channel is pending (channel and seq in the session) */
    TPP_LINK_SF2_LEAD_ZERO = 0x08,     /**< the next stream frame gets the extra 00 in front */
    TPP_LINK_SF2_HELLO_TAKEN = 0x10,   /**< hello_last_taken holds a time */
    TPP_LINK_SF2_SETUP_QUEUED = 0x20,  /**< my SETUP is queued on channel 0 and not yet in flight */
    TPP_LINK_SF2_PING_QUEUED = 0x40,   /**< a PING is queued on channel 0 */
    TPP_LINK_SF2_LOST_PENDING = 0x80   /**< a module asked for a session loss; loss_cause holds the cause */
};

/** Bits of tpp_link_channel.flags. */
enum {                                  /* NOLINT(performance-enum-size): C11 gives an enum no type */
    TPP_LINK_CF_FINISHED = 0x01,        /**< a final status exists in this session (receiver) */
    TPP_LINK_CF_HAVE_BE = 0x02,         /**< a best-effort seq was accepted (receiver) */
    TPP_LINK_CF_FINAL_ACK = 0x04,       /**< a final ACK is pending */
    TPP_LINK_CF_PROGRESS_ACK = 0x08,    /**< a progress ACK is pending */
    TPP_LINK_CF_CANCEL_IN_FLIGHT = 0x10 /**< if_slot_or_call is a caller entry whose CANCEL is in flight */
};

/** Values of tpp_link_channel.if_state (spec.md section 14.2, the sender of one acknowledged message). */
enum {                        /* NOLINT(performance-enum-size): C11 gives an enum no type */
    TPP_LINK_IF_IDLE = 0,     /**< nothing in flight */
    TPP_LINK_IF_SENDING = 1,  /**< packets of the message are being taken */
    TPP_LINK_IF_WAITING = 2,  /**< last packet taken, waiting for the final ACK */
    TPP_LINK_IF_BUSY_WAIT = 3 /**< final ACK BUSY, waiting to send the same message again */
};

/** Values of the state of a reassembly slot, a transmit slot, an issued call, a served call and a PING. */
enum { /* NOLINT(performance-enum-size): C11 gives an enum no type */
    /** @{ */ TPP_LINK_RS_FREE = 0,
    TPP_LINK_RS_FILLING = 1, /**< reassembly slot (spec.md section 14.3) */ /** @} */
    /** @{ */ TPP_LINK_TS_FREE = 0,
    TPP_LINK_TS_QUEUED = 1,
    TPP_LINK_TS_SENDING = 2,
    TPP_LINK_TS_WAIT_ACK = 3,
    TPP_LINK_TS_BUSY_WAIT = 4, /**< transmit slot */ /** @} */
    /// only in a session loss: the result of an acknowledged publish is still to be reported
    TPP_LINK_TS_FAILED = 5,
    /** @{ */ TPP_LINK_CO_FREE = 0,
    TPP_LINK_CO_ISSUED = 1,
    TPP_LINK_CO_WAITING = 2,
    TPP_LINK_CO_REPLIED = 3,
    TPP_LINK_CO_CANCELLING = 4, /**< issued call (spec.md section 14.4) */ /** @} */
    /** @{ */ TPP_LINK_CI_FREE = 0,
    TPP_LINK_CI_RESERVED = 1,
    TPP_LINK_CI_HANDLING = 2,
    TPP_LINK_CI_REPLYING = 3, /**< served call (spec.md section 14.5) */ /** @} */
    /** @{ */ TPP_LINK_PS_IDLE = 0,
    TPP_LINK_PS_QUEUED = 1,
    TPP_LINK_PS_IN_FLIGHT = 2 /**< PING */ /** @} */
};

#endif /* TPP_LINK_CORE_LIMITS_H_ */
