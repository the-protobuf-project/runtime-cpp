// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/connect.h
 * The factories of the UDP driver (api.md section 1.4): connect opens a socket, binds it
 * and fixes the peer, and owns it, so closing the conn closes the socket; use borrows a
 * socket the caller made and never closes it. Both fill a tpp_link_conn
 * (link/drivers/conn/conn.h), the same type for every transport. The unit size stated is
 * options->mtu (default TPP_HOST_UDP_MTU); a facts bit the configuration requires and UDP
 * lacks (ORDERED, RELIABLE) is UNSUPPORTED, and so is an options->mtu
 * outside 24..TPP_HOST_UDP_MTU (spec.md section 4.5: unit 24..1400 bytes, so
 * packet 20..1396) or a config->mtu above the unit size stated; a config->mtu below 24 is
 * INVALID_ARGUMENT (the core: no room for the CRC trailer). The facts stated are
 * BOUNDARIES only.
 * Options of the release before wake_signal (a struct_size below sizeof, from
 * TPP_LINK_UDP_OPTIONS_SIZE_1_2 up) are taken and read wake_signal as NULL, so there is
 * no wake. The nonce source is config->nonce, or the board's source (TPP_BOARD_NONCE of
 * its board.h: on a computer the operating system's generator) when the configuration
 * gives none.
 * @ingroup link_udp */
#ifndef TPP_LINK_UDP_CONNECT_H_
#define TPP_LINK_UDP_CONNECT_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"
#include "link/drivers/udp/udp.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The smallest unit size UDP can carry: a packet of at least 20 bytes and the 4 bytes of
 * the CRC trailer (spec.md section 4.5). */
#define TPP_LINK_UDP_MIN_UNIT 24u

/** What the application chooses for UDP. NULL options are the defaults. Write
 * TPP_LINK_HEAD(tpp_link_udp_options) first. */
typedef struct tpp_link_udp_options {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< sizeof and TPP_LINK_ABI_VERSION, written by the caller */ /** @} */
    /// connect: the local IPv4 address to bind; NULL = 0.0.0.0, so that the route to the
    /// peer picks it. Use: ignored
    const char *bind_ip;
    /** @{ */ uint32_t bind_port, mtu; /**< connect: the local port, 0 = any (ignored by use); the unit size stated, 24..1400, 0 = TPP_HOST_UDP_MTU */ /** @} */
    /// NULL, or receives the TPP_LINK_T_* bits that were required and are missing (0
    /// otherwise)
    uint32_t *missing;
    int *os_error; /**< NULL, or receives errno when the result is TPP_LINK_E_IO */
    /// ABI 1.3: NULL, or the application's initialised signal that tpp_link_conn_wake
    /// wakes and the wait sleeps on (api.md section 7.2); a struct_size below 1.3 reads
    /// NULL
    tpp_os_signal *wake_signal;
} tpp_link_udp_options;

/** The size of tpp_link_udp_options before ABI 1.3 (without wake_signal): a struct_size
 * from here upwards is taken, and a field beyond the struct_size reads as zero. */
#define TPP_LINK_UDP_OPTIONS_SIZE_1_2 (sizeof(void *) == 8u ? 40u : 28u)

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_udp_options) == 48,
                       "udp options are 48 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_udp_options) == 32,
                       "udp options are 32 bytes on 32 bits");
#endif

/**
 * Open a socket bound to options->bind_ip:bind_port (no bind_ip: the wildcard address
 0.0.0.0, and the kernel chooses the local address by the route to
 * the peer, as a dial does), send to address (the peer, "a.b.c.d:port") and join it to a
 link in memory. The conn owns the socket.
 * OK; INVALID_ARGUMENT (null, address, option, bad configuration, memory not aligned);
 ABI_MISMATCH; BUFFER_TOO_SMALL (memory_len below
 * tpp_link_conn_memory_size); UNSUPPORTED; IO (the operating system refused:
 options->os_error gets errno). On any failure nothing stays open and conn is zeroed.
 @param conn receives the connection @param address the peer, host:port @param options the
 options @param config the configuration @param memory the caller memory,
 tpp_link_conn_memory_size bytes @param memory_len the bytes at memory @return
 TPP_LINK_OK, or an error code as above */
int32_t tpp_link_udp_connect(tpp_link_conn *conn, const char *address,
                             const tpp_link_udp_options *options,
                             const tpp_link_config *config, void *memory,
                             uint32_t memory_len);

/**
 * As connect, over a socket the caller made: a connected, non-blocking datagram socket
 (else INVALID_ARGUMENT). The conn never closes it, and leaves its
 * flags and address as they were.
 @param conn receives the connection @param socket a connected non-blocking datagram
 socket @param options the options @param config the configuration @param memory the
 caller memory, tpp_link_conn_memory_size bytes @param memory_len the bytes at memory
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_udp_use(tpp_link_conn *conn, int socket,
                         const tpp_link_udp_options *options,
                         const tpp_link_config *config, void *memory,
                         uint32_t memory_len);

/**
 * The transport half of the factories, for the C++ ones: fills the slot, the operations
 and the close of conn with the socket (address non-NULL: open and own
 * it; address NULL: borrow socket) and does not touch the link. The same results; on
 failure conn is as it was.
 @param conn the conn that tpp_link_conn_begin made @param address the peer to open a
 socket to, or NULL @param socket the socket to borrow when address is NULL @param options
 the options @return the transport half of the factories, for the C++ ones */
int32_t tpp_link_udp_attach(tpp_link_conn *conn, const char *address, int socket,
                            const tpp_link_udp_options *options);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_UDP_CONNECT_H_ */
