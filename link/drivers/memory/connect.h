// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/connect.h
 * The factories of the memory driver (api.md section 1.4): the transport is one end of a
 * tpp_host_pair that the caller holds. connect takes the end over, so closing the conn
 * closes the end (tpp_host_pair_close: its send and receive then answer BAD_STATE); use
 * borrows it and leaves it exactly as it was, so the caller can use it again. The facts
 * stated are those of the end (pair.h): a required bit the end lacks (ORDERED, RELIABLE)
 * is UNSUPPORTED, and so is a config->mtu above the unit size of the end. There is
 * nothing to open, so IO never comes back. The nonce source is config->nonce, or the
 * board's source (TPP_BOARD_NONCE of its board.h: on a computer the operating system's
 * generator) when the configuration gives none. Options of the release before wake_signal
 * (a struct_size from TPP_LINK_MEMORY_OPTIONS_SIZE_1_2 up) are taken and read wake_signal
 * as NULL.
 * @ingroup link_memory */
#ifndef TPP_LINK_MEMORY_CONNECT_H_
#define TPP_LINK_MEMORY_CONNECT_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"
#include "link/drivers/memory/pair.h"
#include "link/platforms/os/os.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What the application chooses for the memory driver. NULL options are the defaults.
 * Write TPP_LINK_HEAD(tpp_link_memory_options) first. */
typedef struct tpp_link_memory_options {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< sizeof and TPP_LINK_ABI_VERSION, written by the caller */ /** @} */
    /// NULL, or receives the TPP_LINK_T_* bits that were required and are missing (0
    /// otherwise)
    uint32_t *missing;
    /// ABI 1.3: NULL, or the application's initialised signal that gives the conn a wait
    /// and a wake (api.md section 7.2); NULL: wait stays UNSUPPORTED; a struct_size
    /// below 1.3 reads NULL
    tpp_os_signal *wake_signal;
} tpp_link_memory_options;

/** The size of tpp_link_memory_options before ABI 1.3 (without wake_signal): a
 * struct_size from here upwards is taken, and a field beyond the struct_size reads as
 * zero. */
#define TPP_LINK_MEMORY_OPTIONS_SIZE_1_2 (sizeof(void *) == 8u ? 16u : 12u)

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_memory_options) == 24,
                       "memory options are 24 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_memory_options) == 16,
                       "memory options are 16 bytes on 32 bits");
#endif

/**
 * Take end (0 or 1) of pair over and join it to a link in memory; the conn owns the end.
 OK; INVALID_ARGUMENT (null, end above 1, bad configuration,
 * memory not aligned); ABI_MISMATCH; BUFFER_TOO_SMALL; UNSUPPORTED; BAD_STATE (the end is
 closed). On any failure the end is as it was and conn is zeroed.
 @param conn receives the connection @param pair the pair @param end the end to take, 0 or
 1 @param options the options @param config the configuration @param memory the caller
 memory, tpp_link_conn_memory_size bytes @param memory_len the bytes at memory @return
 TPP_LINK_OK, or an error code as above */
int32_t tpp_link_memory_connect(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end,
                                const tpp_link_memory_options *options,
                                const tpp_link_config *config, void *memory,
                                uint32_t memory_len);

/** As connect, over an end the conn only borrows: closing the conn leaves the end open
 * and usable. @param conn receives the connection @param pair the pair @param end the end
 * to borrow, 0 or 1 @param options the options @param config the configuration
 * @param memory the caller memory, tpp_link_conn_memory_size bytes @param memory_len the
 * bytes at memory @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_memory_use(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end,
                            const tpp_link_memory_options *options,
                            const tpp_link_config *config, void *memory,
                            uint32_t memory_len);

/** The transport half of the factories, for the C++ ones (see tpp_link_udp_attach): owned
 * non-zero takes the end over. No wait and no wake: attach_signal with no signal.
 * @param conn the conn that tpp_link_conn_begin made @param pair the pair @param end the
 * end, 0 or 1 @param owned non-zero to take the end over @return the transport half of
 * the factories, for the C++ ones (see tpp_link_udp_attach) */
int32_t tpp_link_memory_attach(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end,
                               int owned);

/**
 * As attach, and with a wake signal (api.md section 7.2): the conn gets a wait that
 sleeps on it until its time or a wake, and a wake that wakes it (any task or interrupt).
 The
 * signal is the application's, initialised by the task that runs the loop and kept alive
 until the conn is closed; NULL is as attach. The wire has no signal: a unit that
 * the peer end puts in does not end the wait, and the queues have no atomics, so both
 ends are driven by one task, and the wake is for an interrupt or a task that does not
 touch the wire.
 @param conn the conn that tpp_link_conn_begin made @param pair the pair @param end the
 end, 0 or 1 @param owned non-zero to take the end over @param wake the application's
 signal @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_memory_attach_signal(tpp_link_conn *conn, tpp_host_pair *pair,
                                      uint32_t end, int owned, tpp_os_signal *wake);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_MEMORY_CONNECT_H_ */
