// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/connect.c The factories of the UDP driver; see connect.h. The
 * calls to the system are those of the sockets port that the build names (TPP_SOCKETS_H).
 * @ingroup link_udp */
#include TPP_SOCKETS_H

#include <string.h>

#include "board.h"
#include "link/drivers/udp/connect.h"

TPP_LINK_STATIC_ASSERT(sizeof(tpp_host_udp) <= TPP_LINK_CONN_SLOT_BYTES,
                       "the state of the UDP driver fits the slot of a conn");

/** The local address of a connect when options give none: the wildcard. The socket is
   connected to the peer, so the kernel takes the local address from the route to the
   peer, as a dial does; 127.0.0.1 would reach nothing that is not on this machine. */
static const char kAnyAddress[] = "0.0.0.0";

/** The defaults: what NULL options mean. */
static const tpp_link_udp_options kDefaults = {
    sizeof(tpp_link_udp_options), TPP_LINK_ABI_VERSION, NULL, 0u, 0u, NULL, NULL, NULL};

/** The options to use: the given ones or the defaults; ABI_MISMATCH for a struct below
   the size of the release before wake_signal (a smaller one is taken, with no signal),
   INVALID_ARGUMENT for a port that is no port. @param given the caller's options, or NULL
   @param out receives the options to use @return TPP_LINK_OK, or an error code as above
 */
static int32_t options_of(const tpp_link_udp_options *given,
                          const tpp_link_udp_options **out) {
    *out = given != NULL ? given : &kDefaults;
    if ((*out)->struct_size < TPP_LINK_UDP_OPTIONS_SIZE_1_2) {
        return TPP_LINK_E_ABI_MISMATCH;
    }
    if ((*out)->missing != NULL) {
        *(*out)->missing =
            0u; /* the bits that are missing: none, unless UNSUPPORTED says which */
    }
    return (*out)->bind_port > 65535u ? TPP_LINK_E_INVALID_ARGUMENT : TPP_LINK_OK;
}

/** The signal of the options: NULL when the struct given ends before wake_signal (ABI 1.2
 * and older callers). @param o the options @return the signal, or NULL */
static tpp_os_signal *wake_of(const tpp_link_udp_options *o) {
    return o->struct_size >= sizeof *o ? o->wake_signal : NULL;
}

/** The unit size and the facts that UDP states; UNSUPPORTED for a unit size
 * outside 24..TPP_HOST_UDP_MTU (spec.md section 4.5: a packet of 20 bytes and the CRC
 * trailer). @param o the options @param mtu receives the unit size @param flags receives
 * the facts @return TPP_LINK_OK, or UNSUPPORTED */
static int32_t facts(const tpp_link_udp_options *o, uint32_t *mtu, uint32_t *flags) {
    *mtu = o->mtu == 0u ? TPP_HOST_UDP_MTU : o->mtu;
    *flags = TPP_LINK_T_BOUNDARIES;
    return (*mtu < TPP_LINK_UDP_MIN_UNIT || *mtu > TPP_HOST_UDP_MTU)
               ? TPP_LINK_E_UNSUPPORTED
               : TPP_LINK_OK;
}

/** Split "a.b.c.d:port" into the address text (ip, ip_cap bytes) and the port; 0 on
 * success. @param address the text to split @param ip receives the address text
 * @param ip_cap its bytes @param port receives the port @return 0 on success, -1 for a
 * bad address */
static int split(const char *address, char *ip, size_t ip_cap, uint16_t *port) {
    const char *colon = address == NULL ? NULL : strrchr(address, ':');
    if (colon == NULL || colon == address || (size_t)(colon - address) >= ip_cap ||
        colon[1] == '\0') {
        return -1;
    }
    memcpy(ip, address, (size_t)(colon - address));
    ip[colon - address] = '\0';
    unsigned long v = 0ul;
    for (const char *p = colon + 1; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') {
            return -1;
        }
        v = v * 10ul + (unsigned long)(*p - '0');
        if (v > 65535ul) {
            return -1;
        }
    }
    *port = (uint16_t)v;
    return v == 0ul ? -1 : 0;
}

/** Close the socket in the slot (the close of a conn that owns it). @param state the
 * conn's slot */
static void close_slot(void *state) {
    tpp_host_udp_close((tpp_host_udp *)state);
}

/** The wait hook: the socket in the slot is polled until a datagram may be there or the
 * time comes. @param state the conn's slot @param until_ms the latest time to return, in
 * ms @return as tpp_host_udp_wait */
static int32_t wait_slot(void *state, uint64_t until_ms) {
    return tpp_host_udp_wait((tpp_host_udp *)state, until_ms);
}

/** The wake hook: the signal of the socket is woken (UNSUPPORTED when the options gave
 * none). @param state the conn's slot @return TPP_LINK_OK, or UNSUPPORTED */
static int32_t wake_slot(void *state) {
    return tpp_host_udp_wake((tpp_host_udp *)state);
}

/** The hooks of this driver: a wait and a wake, no events (the socket is up at the first
 * step). */
static const tpp_link_conn_hooks kHooks = {
    sizeof(tpp_link_conn_hooks), TPP_LINK_ABI_VERSION, NULL, wait_slot, wake_slot};

/** Open the socket in u and fix its peer; a refusal of the operating system is IO, with
 * its errno in *os_error. @param u the socket's state @param address the peer,
 * "a.b.c.d:port" @param o the options @param mtu the unit size @return TPP_LINK_OK,
 * INVALID_ARGUMENT for a bad address, IO, or another error code */
static int32_t open_and_connect(tpp_host_udp *u, const char *address,
                                const tpp_link_udp_options *o, uint32_t mtu) {
    char ip[16];
    uint16_t port = 0u;
    if (split(address, ip, sizeof ip, &port) != 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    int32_t rc = tpp_host_udp_open(u, o->bind_ip != NULL ? o->bind_ip : kAnyAddress,
                                   (uint16_t)o->bind_port, mtu);
    if (rc == TPP_LINK_OK) {
        rc = tpp_host_udp_connect(u, ip, port);
        if (rc != TPP_LINK_OK) {
            tpp_host_udp_close(u);
        }
    }
    if (rc == TPP_LINK_E_BAD_STATE) {
        if (o->os_error != NULL) {
            *o->os_error = u->last_errno;
        }
        rc = TPP_LINK_E_IO;
    }
    return rc;
}

/** Take a socket the caller made: a datagram socket with a peer, in non-blocking mode.
 * @param u the socket's state @param socket the caller's socket @param mtu the unit size
 * @return TPP_LINK_OK, or INVALID_ARGUMENT for a socket that is not such */
static int32_t borrow(tpp_host_udp *u, int socket, uint32_t mtu) {
    int type = 0;
    socklen_t n = (socklen_t)sizeof type;
    char peer[128];
    socklen_t peer_n = (socklen_t)sizeof peer;
    int fl = socket < 0 ? -1 : tpp_sock_fcntl(socket, TPP_SOCK_F_GETFL, 0);
    if (fl < 0 || (fl & TPP_SOCK_O_NONBLOCK) == 0 ||
        tpp_sock_getsockopt(socket, SOL_SOCKET, SO_TYPE, &type, &n) != 0 ||
        type != SOCK_DGRAM ||
        tpp_sock_getpeername(socket, (struct sockaddr *)peer, &peer_n) != 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(u, 0, sizeof *u);
    u->fd = socket;
    u->connected = 1;
    u->mtu = mtu;
    return TPP_LINK_OK;
}

int32_t tpp_link_udp_attach(tpp_link_conn *conn, const char *address, int socket,
                            const tpp_link_udp_options *options) {
    const tpp_link_udp_options *o = NULL;
    uint32_t mtu = 0u, flags = 0u;
    int32_t rc = conn == NULL ? TPP_LINK_E_INVALID_ARGUMENT : options_of(options, &o);
    if (rc == TPP_LINK_OK) {
        rc = facts(o, &mtu, &flags);
    }
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    tpp_host_udp *u = (tpp_host_udp *)(void *)conn->slot.bytes;
    rc = address != NULL ? open_and_connect(u, address, o, mtu) : borrow(u, socket, mtu);
    if (rc == TPP_LINK_OK) {
        tpp_link_transport_ops ops;
        rc = tpp_host_udp_ops(u, &ops);
        if (rc == TPP_LINK_OK) {
            tpp_link_conn_bind(conn, &ops, close_slot, address != NULL);
            tpp_host_udp_set_wake(u, wake_of(o));
            tpp_link_conn_hook(conn, &kHooks);
        } else if (address != NULL) {
            tpp_host_udp_close(u);
        }
    }
    if (rc != TPP_LINK_OK) {
        memset(conn->slot.bytes, 0, sizeof conn->slot.bytes);
    }
    return rc;
}

/** Both factories: begin, attach, finish. @param conn the conn to make @param address the
 * peer to connect to, or NULL to use socket @param socket the caller's socket, when
 * address is NULL @param options the options, or NULL @param config the link's config
 * @param memory the caller memory @param memory_len its bytes @return TPP_LINK_OK, or an
 * error code */
static int32_t make(tpp_link_conn *conn, const char *address, int socket,
                    const tpp_link_udp_options *options, const tpp_link_config *config,
                    void *memory, uint32_t memory_len) {
    const tpp_link_udp_options *o = NULL;
    uint32_t mtu = 0u, flags = 0u, lacking = 0u;
    int32_t rc = options_of(options, &o);
    if (rc == TPP_LINK_OK) {
        rc = facts(o, &mtu, &flags);
    }
    if (rc != TPP_LINK_OK) {
        if (conn != NULL) {
            memset(conn, 0, sizeof *conn);
        }
        return rc;
    }
    rc = tpp_link_conn_begin(conn, config, mtu, flags, TPP_BOARD_NONCE, &lacking, memory,
                             memory_len);
    if (rc != TPP_LINK_OK) {
        if (o->missing != NULL) {
            *o->missing = lacking;
        }
        return rc;
    }
    rc = tpp_link_udp_attach(conn, address, socket, o);
    return rc != TPP_LINK_OK ? tpp_link_conn_fail(conn, rc, o->missing, 0u, NULL, 0)
                             : tpp_link_conn_finish(conn);
}

int32_t tpp_link_udp_connect(tpp_link_conn *conn, const char *address,
                             const tpp_link_udp_options *options,
                             const tpp_link_config *config, void *memory,
                             uint32_t memory_len) {
    return make(conn, address, -1, options, config, memory,
                memory_len); /* no address: the socket -1 is refused */
}

int32_t tpp_link_udp_use(tpp_link_conn *conn, int socket,
                         const tpp_link_udp_options *options,
                         const tpp_link_config *config, void *memory,
                         uint32_t memory_len) {
    return make(conn, NULL, socket, options, config, memory, memory_len);
}
