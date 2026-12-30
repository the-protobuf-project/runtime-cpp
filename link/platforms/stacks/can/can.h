// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/can/can.h
 * The CAN port (api.md section 7.4; spec.md section 4.8): the one small interface between the CAN driver and the vendor's CAN controller or the simulated bus. Chosen by
 * the build, as the UART port is. The calls never block (wait aside), never call into Link and keep no global: all state is in the caller's tpp_can. Results are TPP_LINK_OK
 * or a negative TPP_LINK_E_*. Events come in the order they happened. One addition to api.md: tpp_can_now_ms, the clock of the port, so that a simulated bus can have virtual time.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_CAN_CAN_H_
#define TPP_LINK_PLATFORMS_STACKS_CAN_CAN_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes of caller storage of a CAN port; each port static-asserts that its state fits. */
#define TPP_CAN_BYTES 64u

/** The storage of one CAN port: raw bytes aligned for a 64-bit integer or a pointer. A zeroed tpp_can is closed. */
typedef union tpp_can {
    uint64_t align_;                 /**< only for the alignment */
    void *align_ptr_;                /**< only for the alignment */
    uint8_t bytes[TPP_CAN_BYTES];    /**< the port's state */
} tpp_can;

/** Frame flag: a 29-bit identifier (IDE); without it, 11 bits. */
#define TPP_CAN_F_EXT 1u
/** Frame flag: the CAN FD format (FDF). */
#define TPP_CAN_F_FD 2u
/** Frame flag: bit rate switch; only with FD. */
#define TPP_CAN_F_BRS 4u

/** One frame: the identifier, TPP_CAN_F_* flags, the data length (0..8, with FD also 12 16 20 24 32 48 64) and the data. */
typedef struct tpp_can_frame {
    uint32_t id;                     /**< the identifier: 11 or 29 bits */
    uint8_t flags;                   /**< TPP_CAN_F_* */
    uint8_t len;                     /**< the data length */
    uint8_t data[64];                /**< the data */
} tpp_can_frame;

/** A filter: passes a frame when (frame.id & mask) == (id & mask) and the EXT flags are equal. */
typedef struct tpp_can_filter {
    uint32_t id;                     /**< the identifier */
    uint32_t mask;                   /**< the mask: the bits of id that must match */
    uint8_t flags;                   /**< TPP_CAN_F_EXT or 0 */
} tpp_can_filter;

/** State: the controller takes no part in the bus. */
#define TPP_CAN_STOPPED 0
/** State: below 128 error counts (the warning level included). */
#define TPP_CAN_ERROR_ACTIVE 1
/** State: 128 error counts and above. */
#define TPP_CAN_ERROR_PASSIVE 2
/** State: 256 error counts and above; the controller takes no part in the bus. */
#define TPP_CAN_BUS_OFF 3

/** Event: a frame was received (event.frame). */
#define TPP_CAN_EV_FRAME 1
/** Event: the frame written with this tag is on the bus (ok 1), or was dropped by abort (ok 0). */
#define TPP_CAN_EV_SENT 2
/** Event: the state changed (event.state is the new one). */
#define TPP_CAN_EV_STATE 3
/** Event: frames were lost before the application saw them (event.count of them; 0: not known). */
#define TPP_CAN_EV_OVERRUN 4

/** One event of the port: its kind (TPP_CAN_EV_*), the tag of a SENT, the count of an OVERRUN, the new state or ok of a SENT, and a frame. */
typedef struct tpp_can_event {
    uint32_t kind;                   /**< the kind: TPP_CAN_EV_* */
    uint32_t tag;                    /**< the tag given to write, of a SENT */
    uint32_t count;                  /**< the number of frames lost, of an OVERRUN */
    uint8_t state;                   /**< the new state, of a STATE */
    uint8_t ok;                      /**< whether the frame went out, of a SENT */
    tpp_can_frame frame;             /**< the frame of a FRAME */
} tpp_can_event;

/** Capability: FD frames. */
#define TPP_CAN_CAP_FD 1u
/** Capability: frames of one identifier leave in the order written, so the engine may write more than one at a time. */
#define TPP_CAN_CAP_FIFO 2u
/** Capability: the controller leaves bus-off by itself; tpp_can_recover is not needed. */
#define TPP_CAN_CAP_AUTO_RECOVER 4u

/** Opens a port by name (a SocketCAN interface, a Zephyr CAN device, the TWAI controller of a board). OK, INVALID_ARGUMENT, or IO (nothing stays open).
 * @param c the storage of the port @param name the name of the interface, device or controller @return TPP_LINK_OK, or an error code as above */
int32_t tpp_can_open(tpp_can *c, const char *name);

/** Uses a port that the application has set up (a descriptor, a device, a node); tpp_can_close leaves it. OK or INVALID_ARGUMENT.
 * @param c the storage of the port @param handle the application's descriptor, device or node @return TPP_LINK_OK or TPP_LINK_E_INVALID_ARGUMENT */
int32_t tpp_can_adopt(tpp_can *c, int handle);

/** Sets the filters (the port may pass more than asked, never less); BUFFER_TOO_SMALL: more than the hardware has (the port then passes what it can).
 * @param c the port @param f the filters @param n how many there are at f @return TPP_LINK_OK, or an error code as above */
int32_t tpp_can_filters(tpp_can *c, const tpp_can_filter *f, uint32_t n);

/** Queues a frame; its SENT event carries tag. OK; WOULD_BLOCK (queue full); UNSUPPORTED (a format the port lacks); IO (bus-off or stopped).
 * @param c the port @param f the frame @param tag what its SENT event carries @return TPP_LINK_OK, or an error code as above */
int32_t tpp_can_write(tpp_can *c, const tpp_can_frame *f, uint32_t tag);

/** Takes the next event: 1 filled, 0 none now.
 * @param c the port @param ev where the event goes @return 1 when ev was filled, 0 when there is none now */
int32_t tpp_can_next(tpp_can *c, tpp_can_event *ev);

/** Drops the frames not yet on the bus (their SENT events say ok 0); returns how many (the best the port can do).
 * @param c the port @return how many frames were dropped */
int32_t tpp_can_abort(tpp_can *c);

/** Leaves bus-off now: OK; BAD_STATE when not in bus-off (OK when the port does it by itself).
 * @param c the port @return TPP_LINK_OK, or an error code as above */
int32_t tpp_can_recover(tpp_can *c);

/** Sleeps until an event may be there or until_ms of tpp_can_now_ms (UINT64_MAX: for ever); OK, also when it returns early.
 * @param c the port @param until_ms the time of tpp_can_now_ms to wait until, UINT64_MAX for ever @return TPP_LINK_OK (a port may answer TPP_LINK_E_BAD_STATE when closed) */
int32_t tpp_can_wait(tpp_can *c, uint64_t until_ms);

/** The capabilities of the port: TPP_CAN_CAP_*. @param c the port @return the TPP_CAN_CAP_* bits */
uint32_t tpp_can_caps(const tpp_can *c);

/** The clock of the port in milliseconds: the system's, or the virtual time of a simulated bus. @param c the port @return the time, in milliseconds */
uint64_t tpp_can_now_ms(const tpp_can *c);

/** Closes what tpp_can_open opened; the port is then closed. Harmless on a closed one and twice. @param c the port */
void tpp_can_close(tpp_can *c);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_CAN_CAN_H_ */
