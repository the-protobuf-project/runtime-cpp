/** @file link/drivers/can/isotp.h
 * The ISO-TP engine of the CAN binding (spec.md section 4.8): Link's own, one sender and one receiver for each link, no allocation, no clock of its own (every call that
 * depends on time is given now_ms), no port: frames go in and out as bytes. The functions that need no state (the frame data lengths, the split of a unit, the flow
 * control frame, the identifiers) are the function cases of can.linkvec (docs/vectors.md); the sender and the receiver are state machines that the driver runs.
 * Where spec.md does not say (the WAIT that exceeds WFTmax: the fourth aborts; a frame too short for its PCI in the middle of a reception: counted CAN_BAD_FRAME, the
 * reception goes on), the choice is written at the function.
 * @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_ISOTP_H_
#define TPP_LINK_DRIVERS_CAN_ISOTP_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The largest data length of a frame (CAN FD). */
#define TPP_ISOTP_MAX_FRAME 64u
/** The largest unit: the length of an escaped first frame is not limited by 16 bits here, but spec.md 4.8 limits a unit to 65535 bytes. */
#define TPP_ISOTP_MAX_UNIT 65535u
/** N_As, N_Ar, N_Bs and N_Cr in milliseconds: fixed in spec.md 4.8. */
#define TPP_ISOTP_TIMEOUT_MS 1000u
/** WFTmax: the number of consecutive WAITs a sender takes; the next one aborts. */
#define TPP_ISOTP_WFT_MAX 3u

/** The counters of the binding (spec.md 4.8): each goes up by one for each event of its name. */
typedef struct tpp_isotp_counters {
    /** @{ */ uint32_t bad_frame, unexpected, seq, rx_full;  /**< CAN_BAD_FRAME, CAN_UNEXPECTED, CAN_SEQ, CAN_RX_FULL */ /** @} */
    /** @{ */ uint32_t n_as, n_ar, n_bs, n_cr;               /**< the four timeouts */ /** @} */
    /** @{ */ uint32_t rx_overrun, passive, bus_off;         /**< the port's events */ /** @} */
    uint32_t fc_abort;                             /**< CAN_FC_ABORT: the sender aborted on an FC (OVFLW, a status of 3 to 15, the 4th WAIT in a row) */
} tpp_isotp_counters;

/** One frame as the engine makes it and takes it: the data bytes and how many (0 to 64). */
typedef struct tpp_isotp_frame {
    uint8_t len;                       /**< frame data length: 0 to 8, or an FD length up to 64 */
    uint8_t data[TPP_ISOTP_MAX_FRAME]; /**< the data bytes */
} tpp_isotp_frame;

/** The smallest valid frame data length of CAN FD that holds n bytes (n up to 8: n; then 12, 16, 20, 24, 32, 48, 64); 0 for n above 64. @param n the bytes to hold @return the data length, or 0 for n above 64 */
uint32_t tpp_isotp_fd_len(uint32_t n);

/** The shape of the split of a unit (the can_shape function): what a sender will put on the bus, without the bytes. */
typedef struct tpp_isotp_shape {
    uint8_t first[6];                  /**< the PCI bytes of the first frame */
    uint8_t first_pci;                 /**< how many of them: 1 (SF), 2 (SF of an FD frame, FF), 6 (the escape) */
    uint8_t first_f;                   /**< the frame data length of the first frame */
    uint32_t first_bytes;              /**< the unit bytes in it */
    uint32_t cfs;                      /**< the number of CFs */
    /** @{ */ uint8_t last_seq, last_f;          /**< the sequence number and the frame data length of the last CF (cfs above 0) */ /** @} */
} tpp_isotp_shape;

/**
 * Computes the shape of a unit of len bytes sent as classic (fd 0, txdl 8) or CAN FD (fd 1, txdl one of 8, 12, 16, 20, 24, 32, 48, 64). OK; INVALID_ARGUMENT for a len
 * of 0 or above 65535, a txdl that is not valid for the format, or a NULL.
 @param fd 1 for CAN FD, 0 for classic @param txdl the TX_DL @param len the length of the unit @param shape receives the shape @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_shape_of(int fd, uint32_t txdl, uint32_t len, tpp_isotp_shape *shape);

/** The state of a split: the frames of one unit, one at a time (caller storage; the unit is read, never copied, and must stay until the end). */
typedef struct tpp_isotp_split {
    const uint8_t *unit;               /**< the unit */
    /** @{ */ uint32_t len, off;                 /**< its length; the bytes already put in frames */ /** @} */
    /** @{ */ uint8_t fd, txdl, seq, started;    /**< the format, TX_DL, the sequence number of the next CF, whether the first frame is made */ /** @} */
} tpp_isotp_split;

/** Starts the split of a unit (see tpp_isotp_shape_of for the arguments). OK; INVALID_ARGUMENT, and no frame is made, as spec.md 4.8 says for a unit of 0 bytes. @param sp the split @param fd 1 for CAN FD, 0 for classic @param txdl the TX_DL @param unit the unit @param len its length @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_split_begin(tpp_isotp_split *sp, int fd, uint32_t txdl, const uint8_t *unit, uint32_t len);

/** The next frame of the split into *f (an SF or an FF first, then CFs; an FD frame is filled with CC to a valid length). 1: made; 0: the unit is all in frames. @param sp the split @param f receives the frame @return 1 when a frame was made, 0 when the unit is all in frames */
int32_t tpp_isotp_split_next(tpp_isotp_split *sp, tpp_isotp_frame *f);

/** The FC CTS of a receiver: 30, bs, stmin (stmin 0 to 127 whole milliseconds). Writes 3 bytes. @param out receives the 3 bytes @param bs the block size @param stmin the STmin, 0 to 127 ms */
void tpp_isotp_fc_make(uint8_t out[3], uint8_t bs, uint8_t stmin);

/** What a sender takes from an FC. */
typedef enum tpp_isotp_fc_kind {
    TPP_ISOTP_FC_BAD = 0,              /**< shorter than 3 bytes */
    TPP_ISOTP_FC_CTS = 1,              /**< continue: bs and stmin_ms are set */
    TPP_ISOTP_FC_WAIT = 2,             /**< wait for the next FC */
    TPP_ISOTP_FC_OVFLW = 3,            /**< overflow: abort */
    TPP_ISOTP_FC_ABORT = 4             /**< a flow status of 3 to 15: abort */
} tpp_isotp_fc_kind;

/** Reads an FC (spec.md 4.8 Sender): the kind; for CTS the BS and the STmin in ms (0..127 as it is, 241..249 are 1, any other is 127). Bytes after the third are padding. @param data the frame data @param len its length @param bs receives the block size @param stmin_ms receives the STmin in ms @return the kind of the FC */
tpp_isotp_fc_kind tpp_isotp_fc_parse(const uint8_t *data, uint32_t len, uint8_t *bs, uint8_t *stmin_ms);

/** The range checks of 4.8 (What a deployment configures): OK, or INVALID_ARGUMENT for BS above 255 or STmin above 127. @param bs the block size @param stmin the STmin @return the range checks of 4.8 (What a deployment configures) */
int32_t tpp_isotp_check_fc(uint32_t bs, uint32_t stmin);

/** OK, or INVALID_ARGUMENT for a priority above 7 or an address above 255. @param p the priority @param ta the target address @param sa the source address @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_check_fixed(uint32_t p, uint32_t ta, uint32_t sa);

/** OK, or INVALID_ARGUMENT for own equal to peer, or a number that tpp_isotp_check_fixed refuses (p of this node, q of the peer). @param own the address of this node @param peer the address of the peer @param p the priority of this node @param q the priority of the peer @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_check_pair(uint32_t own, uint32_t peer, uint32_t p, uint32_t q);

/** OK, or INVALID_ARGUMENT for a unit size below 24 or above 65535. @param u the unit size @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_check_unit(uint32_t u);

/** OK, or INVALID_ARGUMENT for an explicit pair: bits not 11 or 29, an identifier above its format, or the two equal. @param tx_id the identifier this node sends with @param rx_id the identifier it takes @param bits 11 or 29 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_check_explicit(uint32_t tx_id, uint32_t rx_id, int bits);

/**
 * One FC of a series that a sender waits on (can_fc_seq); *waits counts the WAITs in a row for this block (zero it at its start). Returns BAD for a frame under 3 bytes (counted
 * CAN_BAD_FRAME, nothing else changes); CTS (*waits is 0, bs and stmin_ms set); WAIT (the 1st to the 3rd in a row); ABORT for an OVFLW, a status of 3 to 15 or the 4th WAIT (CAN_FC_ABORT).
 @param waits the WAITs in a row for this block @param data the frame data @param len its length @param bs receives the block size @param stmin_ms receives the STmin in ms @param ctr the counters @return the kind of the FC, BAD for a frame that is not one */
tpp_isotp_fc_kind tpp_isotp_fc_step(uint8_t *waits, const uint8_t *data, uint32_t len, uint8_t *bs, uint8_t *stmin_ms, tpp_isotp_counters *ctr);

/** The identifier of a frame of the fixed 29-bit form from node sa to node ta with priority p (0..7): (p << 26) | 0xDA0000 | (ta << 8) | sa. @param p the priority, 0 to 7 @param ta the target address @param sa the source address @return the 29-bit identifier */
uint32_t tpp_isotp_id_fixed(uint32_t p, uint32_t ta, uint32_t sa);

/** Whether a node with address own and peer address peer takes a frame of this 29-bit identifier: bits 25..0 are 0xDA, own as TA, peer as SA; the priority is not looked at. @param own the address of this node @param peer the address of the peer @param id the 29-bit identifier @return non-zero when a node with address own and peer address peer takes a frame of this 29-bit identifier */
int tpp_isotp_id_accept(uint32_t own, uint32_t peer, uint32_t id);

/** The largest unit this node sends: min(u, peer_max_packet + 4) (a unit size counts the trailer, a max_packet does not). @param u the unit size of this node @param peer_max_packet the largest packet of the peer @return the largest unit this node sends */
uint32_t tpp_isotp_unit_size(uint32_t u, uint32_t peer_max_packet);

/** What a receiver gives back for one frame: an FC to send and a unit to hand over. */
typedef struct tpp_isotp_rx_out {
    uint8_t fc[3];                     /**< the FC to send, valid when has_fc */
    uint8_t has_fc;                    /**< 1: send fc */
    const uint8_t *unit;               /**< the unit that is complete: in the buffer of the receiver, valid until the next call; NULL for none */
    uint32_t unit_len;                 /**< its length */
} tpp_isotp_rx_out;

/** The receiver of one direction (caller storage). Zero it, then tpp_isotp_rx_init. */
typedef struct tpp_isotp_rx {
    uint8_t *buf;                      /**< the unit buffer: max_packet + 4 bytes at least */
    /** @{ */ uint32_t cap, max_packet;          /**< its size; the own max_packet */ /** @} */
    /** @{ */ uint32_t len, got;                 /**< the length of the unit under way, the bytes of it received */ /** @} */
    uint8_t ff_len;                    /**< the frame data length of its first frame: no CF is longer, and a shorter one is the last */
    uint64_t t_ms;                     /**< when N_Cr runs from (UINT64_MAX: not running) */
    tpp_isotp_counters *ctr;           /**< the counters (shared with the sender) */
    /** @{ */ uint8_t state, expect, bs, stmin, block;  /**< idle or receiving, the next sequence number, the BS and STmin announced, the CFs left in the block */ /** @} */
} tpp_isotp_rx;

/** Prepares a receiver: its buffer (cap at least max_packet + 4), own max_packet, the BS and STmin it announces (stmin 0..127), the counters. INVALID_ARGUMENT on a NULL or a small buffer. @param rx the receiver @param buf the buffer of the unit @param cap its size, at least max_packet + 4 @param max_packet this node's largest packet @param bs the block size it announces @param stmin the STmin it announces, 0 to 127 @param ctr the counters @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_rx_init(tpp_isotp_rx *rx, uint8_t *buf, uint32_t cap, uint32_t max_packet, uint8_t bs, uint8_t stmin, tpp_isotp_counters *ctr);

/**
 * Gives the receiver one frame of the peer's identifier (spec.md 4.8 Receiver). room says whether the hand-over has room for a unit now. The result is in out (cleared first).
 * A frame during a reception that is an SF or an FF ends it (CAN_UNEXPECTED) and starts a new unit; a CF with a wrong N ends it (CAN_SEQ); an FF that is too long or has no room is
 * answered OVFLW (CAN_RX_FULL); an FC, or a CF with no reception, is CAN_UNEXPECTED; a bad frame is CAN_BAD_FRAME and changes nothing.
 @param rx the receiver @param now_ms the time now, in ms @param data the frame data @param len its length @param room non-zero when the hand-over has room for a unit @param out receives what to do */
void tpp_isotp_rx_frame(tpp_isotp_rx *rx, uint64_t now_ms, const uint8_t *data, uint32_t len, int room, tpp_isotp_rx_out *out);

/** The port has confirmed the FC CTS that rx_frame asked to send: N_Cr runs from now. @param rx the receiver @param now_ms the time now, in ms */
void tpp_isotp_rx_fc_sent(tpp_isotp_rx *rx, uint64_t now_ms);

/** Checks N_Cr: 1 when it has run out (the reception is dropped, CAN_N_CR counted), else 0. @param rx the receiver @param now_ms the time now, in ms @return 1 when N_Cr ran out, else 0 */
int tpp_isotp_rx_tick(tpp_isotp_rx *rx, uint64_t now_ms);

/** Drops the reception under way and every byte of it (a transport down, or N_Ar); nothing is counted. @param rx the receiver */
void tpp_isotp_rx_abort(tpp_isotp_rx *rx);

/** 1 while a reception is under way. @param rx the receiver @return 1 while a reception is under way, else 0 */
int tpp_isotp_rx_busy(const tpp_isotp_rx *rx);

/** The sender of one direction (caller storage): one unit on its way at a time (spec.md 4.8 Sender). Zero it, then tpp_isotp_tx_init. */
typedef struct tpp_isotp_tx {
    tpp_isotp_split sp;                /**< the split of the unit under way */
    tpp_isotp_counters *ctr;           /**< the counters (shared with the receiver) */
    /** @{ */ uint64_t t_ms, cf_at_ms;           /**< when N_As or N_Bs runs from, or the time the next CF may go; when the last CF was confirmed (UINT64_MAX: none): STmin counts from it, across a block */ /** @} */
    uint32_t cfs_left_in_block;        /**< the CFs the FC announced and that are not yet sent (0 with bs 0: all) */
    /** @{ */ uint8_t state, bs, stmin, waits;   /**< idle, ready, sending, waiting for the port or for an FC; the FC's BS and STmin; the consecutive WAITs */ /** @} */
    /** @{ */ uint8_t last, first, fd, txdl;     /**< the frame at the port is the last of the unit, is the first; the format and TX_DL of this link */ /** @} */
} tpp_isotp_tx;

/** Prepares a sender for a link of the format fd (0 classic, 1 CAN FD) and TX_DL (8, or an FD length from 8 to 64). INVALID_ARGUMENT for a bad one. @param tx the sender @param fd 1 for CAN FD, 0 for classic @param txdl the TX_DL @param ctr the counters @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_tx_init(tpp_isotp_tx *tx, int fd, uint32_t txdl, tpp_isotp_counters *ctr);

/** Starts the unit (1 to 65535 bytes; it is read until the transfer ends and must not change). BAD_STATE when a unit is on its way; INVALID_ARGUMENT for a bad length. @param tx the sender @param unit the unit, read until the transfer ends @param len its length, 1 to 65535 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_isotp_tx_start(tpp_isotp_tx *tx, const uint8_t *unit, uint32_t len);

/** 1 when no unit is on its way. @param tx the sender @return 1 when no unit is on its way, else 0 */
int tpp_isotp_tx_idle(const tpp_isotp_tx *tx);

/** The next frame to hand to the port, when one is due (the first frame; a CF after the FC and after STmin): 1 and *f made, else 0. N_As runs from this call to tpp_isotp_tx_sent. @param tx the sender @param now_ms the time now, in ms @param f receives the frame @return 1 and the frame when one is due, else 0 */
int tpp_isotp_tx_next(tpp_isotp_tx *tx, uint64_t now_ms, tpp_isotp_frame *f);

/** The port confirmed the frame given by tx_next. 1: the unit is all sent (an SF or the last CF: it is complete for the sender), else 0. @param tx the sender @param now_ms the time now, in ms @return 1 when the unit is all sent, else 0 */
int tpp_isotp_tx_sent(tpp_isotp_tx *tx, uint64_t now_ms);

/** Gives the sender a frame that is an FC (3 bytes at least): the next CFs may go (CTS), it waits (WAIT; the fourth in a row aborts), or it aborts. CAN_UNEXPECTED when it waits for none, CAN_BAD_FRAME when short. @param tx the sender @param now_ms the time now, in ms @param data the frame data @param len its length, 3 at least */
void tpp_isotp_tx_fc(tpp_isotp_tx *tx, uint64_t now_ms, const uint8_t *data, uint32_t len);

/** Checks N_As and N_Bs: 1 when one has run out (the transfer is aborted and counted), else 0; the caller then tells the port to abort its queued frames. @param tx the sender @param now_ms the time now, in ms @return 1 when a timer ran out and the transfer was aborted, else 0 */
int tpp_isotp_tx_tick(tpp_isotp_tx *tx, uint64_t now_ms);

/** The time the sender next needs a call (a timer, or STmin), UINT64_MAX when none. @param tx the sender @return the time the sender next needs a call (a timer, or STmin), UINT64_MAX when none */
uint64_t tpp_isotp_tx_due(const tpp_isotp_tx *tx);

/** Ends the transfer under way: the unit is lost; nothing is counted (a transport down, or the end of a failed transfer). @param tx the sender */
void tpp_isotp_tx_abort(tpp_isotp_tx *tx);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_CAN_ISOTP_H_ */
