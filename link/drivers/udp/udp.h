// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/udp.h
 * A non-blocking UDP socket to one peer (IPv4), as a transport (api.md section 7). Units
 * are datagrams of at most TPP_HOST_UDP_MTU bytes. Facts stated: BOUNDARIES only. UDP
 * loses, repeats and reorders, and its checksum is optional and weak, so INTEGRITY,
 * ORDERED and RELIABLE are not claimed. The socket is connected to the peer, so the stack
 * drops datagrams from any other address. A datagram longer than the receive buffer (or
 * than TPP_HOST_UDP_MTU) is dropped and counted, never cut: no stack is asked to flag a
 * cut datagram, receive reads one byte more than the room (into the spare byte of the
 * struct) and drops a datagram that fills it. The calls to the system are the tpp_sock_*
 * of the sockets port that the build names (TPP_SOCKETS_H), so the one source serves a
 * computer and lwIP. No allocation; the struct lives in caller memory.
 * @ingroup link_udp */
#ifndef TPP_HOST_UDP_UDP_H_
#define TPP_HOST_UDP_UDP_H_

#include <stdint.h>

#include "link/platforms/os/os.h"
#include "tpp/link/transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The largest unit (datagram payload) in bytes: it fits one Ethernet frame without
 * fragmentation. */
#define TPP_HOST_UDP_MTU 1400u

/** One UDP endpoint. The counters are for tests and diagnostics; last_errno is the errno
 * of the last real failure. */
typedef struct tpp_host_udp {
    int fd;                  /**< -1 when closed */
    int connected;           /**< non-zero once tpp_host_udp_connect succeeded */
    uint32_t mtu;            /**< the unit size stated, 20..TPP_HOST_UDP_MTU */
    int last_errno;          /**< the errno of the last real failure, 0 when none */
    uint32_t oversize_drops; /**< datagrams longer than the receive buffer, dropped */
    uint32_t empty_drops;    /**< zero-length datagrams, dropped */
    /// the byte that receive reads past the room to see a cut datagram; never looked at
    uint8_t spare;
    /// the application's signal that tpp_host_udp_wake wakes and the wait sleeps on, or
    /// NULL (api.md section 7.2)
    tpp_os_signal *wake;
} tpp_host_udp;

/** Open a non-blocking socket bound to bind_ip (NULL = 127.0.0.1) and port (0 =
 * ephemeral). mtu 0 = TPP_HOST_UDP_MTU. @param u the udp @param bind_ip the address to
 * bind, NULL for 127.0.0.1 @param port the port, 0 for an ephemeral one @param mtu the
 * unit size, 0 for TPP_HOST_UDP_MTU @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_udp_open(tpp_host_udp *u, const char *bind_ip, uint16_t port,
                          uint32_t mtu);

/** The local port the socket is bound to (host order); 0 when closed. @param u the udp
 * @return the local port, in host order */
uint16_t tpp_host_udp_port(const tpp_host_udp *u);

/** Fix the one peer (IPv4 text and port). Send is BAD_STATE until this succeeded.
 * @param u the udp @param peer_ip the peer's IPv4 address, as text @param peer_port the
 * peer's port @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_udp_connect(tpp_host_udp *u, const char *peer_ip, uint16_t peer_port);

/** Close the socket (safe to call twice). @param u the udp */
void tpp_host_udp_close(tpp_host_udp *u);

/**
 * Sleep until a datagram may be there (or an error of the socket is pending) or until_ms
 of tpp_os_now_ms() (UINT64_MAX: for ever; a time already past:
 * return at once), or, with a signal given by tpp_host_udp_set_wake, until it is woken (a
 wake that came before ends this at once and is taken out). OK, also when it
 * returns early. INVALID_ARGUMENT for a NULL, BAD_STATE for a closed socket or a poll
 that failed (last_errno). On lwIP a wake that comes during the wait ends it up to
 * TPP_LWIP_WAKE_SLICE_MS late (stacks/sockets/lwip.h); on a computer at once.
 @param u the udp @param until_ms the time to wake at the latest, in ms of tpp_os_now_ms
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_udp_wait(tpp_host_udp *u, uint64_t until_ms);

/** Gives the socket the application's signal (initialised by the task that runs the loop,
 * kept alive while the socket is open), or NULL for none. Before the first wait; never
 * while one runs. @param u the udp @param wake the application's signal, or NULL */
void tpp_host_udp_set_wake(tpp_host_udp *u, tpp_os_signal *wake);

/** Ends a tpp_host_udp_wait that sleeps, or the next one: any task and any interrupt
 * handler. OK; UNSUPPORTED when no signal was given; INVALID_ARGUMENT for a NULL.
 * Allocates nothing. @param u the udp @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_udp_wake(tpp_host_udp *u);

/** Fill out with send, receive and the facts (user = u). BAD_STATE when the socket is not
 * open. @param u the udp @param out receives the operations @return TPP_LINK_OK, or an
 * error code as above */
int32_t tpp_host_udp_ops(tpp_host_udp *u, tpp_link_transport_ops *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_UDP_UDP_H_ */
