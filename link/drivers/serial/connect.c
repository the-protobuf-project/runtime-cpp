// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/serial/connect.c The factories of the serial driver; see connect.h.
 * The line is a UART of the port that the build names (stacks/uart/uart.h); nothing of
 * the system is used here. @ingroup link_serial */
#include "link/drivers/serial/connect.h"

#include <string.h>

#include "board.h"

TPP_LINK_STATIC_ASSERT(sizeof(tpp_host_pty) <= TPP_LINK_CONN_SLOT_BYTES,
                       "the state of the serial driver fits the slot of a conn");

/** The defaults: what NULL options mean. */
static const tpp_link_serial_options kDefaults = {
    sizeof(tpp_link_serial_options), TPP_LINK_ABI_VERSION, 0u, 0u, NULL, NULL, NULL};

/** The options to use: the given ones or the defaults; ABI_MISMATCH for a struct below
 * the size of the release before wake_signal (a smaller one is taken, with no signal).
 * @param given the caller's options, or NULL @param out receives the options to use
 * @return TPP_LINK_OK, or ABI_MISMATCH */
static int32_t options_of(const tpp_link_serial_options *given,
                          const tpp_link_serial_options **out) {
    *out = given != NULL ? given : &kDefaults;
    if ((*out)->struct_size < TPP_LINK_SERIAL_OPTIONS_SIZE_1_2) {
        return TPP_LINK_E_ABI_MISMATCH;
    }
    if ((*out)->missing != NULL) {
        *(*out)->missing =
            0u; /* the bits that are missing: none, unless UNSUPPORTED says which */
    }
    return TPP_LINK_OK;
}

/** The signal of the options: NULL when the struct given ends before wake_signal (callers
 * of the release before ABI 1.3). @param o the options @return the signal, or NULL */
static tpp_os_signal *wake_of(const tpp_link_serial_options *o) {
    return o->struct_size >= sizeof *o ? o->wake_signal : NULL;
}

/** The unit size and the facts that a serial line states; UNSUPPORTED for a unit size
 * outside 20..65535. @param o the options @param mtu receives the unit size @param flags
 * receives the facts @return TPP_LINK_OK, or UNSUPPORTED */
static int32_t facts(const tpp_link_serial_options *o, uint32_t *mtu, uint32_t *flags) {
    *mtu = o->mtu == 0u ? TPP_HOST_PTY_DEFAULT_MTU : o->mtu;
    *flags = TPP_LINK_T_ORDERED;
    return (*mtu < 20u || *mtu > 65535u) ? TPP_LINK_E_UNSUPPORTED : TPP_LINK_OK;
}

/** Close the descriptor in the slot (the close of a conn that owns it). @param state the
 * conn's slot */
static void close_slot(void *state) {
    tpp_host_pty_close((tpp_host_pty *)state);
}

/** The wait hook: the UART in the slot is waited on until bytes may be readable or the
 * time comes. @param state the conn's slot @param until_ms the latest time to return, in
 * ms @return as tpp_host_pty_wait */
static int32_t wait_slot(void *state, uint64_t until_ms) {
    return tpp_host_pty_wait((tpp_host_pty *)state, until_ms);
}

/** The wake hook: the UART in the slot is woken (UNSUPPORTED when it has no signal or
 * queue). @param state the conn's slot @return TPP_LINK_OK, or UNSUPPORTED */
static int32_t wake_slot(void *state) {
    return tpp_host_pty_wake((tpp_host_pty *)state);
}

/** The hooks of this driver: a wait and a wake, no events (a line is up at the first
 * step). */
static const tpp_link_conn_hooks kHooks = {
    sizeof(tpp_link_conn_hooks), TPP_LINK_ABI_VERSION, NULL, wait_slot, wake_slot};

/** Open the device in p; the operating system's refusal is IO, with its errno in
 * *os_error. @param p the port @param cfg its config @param path the device's path
 * @param os_error receives the errno, or NULL @return TPP_LINK_OK, IO, or another error
 * code of the port */
static int32_t open_device(tpp_host_pty *p, const tpp_host_pty_config *cfg,
                           const char *path, int *os_error) {
    int32_t rc = tpp_host_pty_open_device(p, cfg, path);
    if (rc == TPP_LINK_E_BAD_STATE) {
        if (os_error != NULL) {
            *os_error = p->last_errno;
        }
        rc = TPP_LINK_E_IO;
    }
    return rc;
}

int32_t tpp_link_serial_attach(tpp_link_conn *conn, const char *path, int fd,
                               const tpp_link_serial_options *options) {
    const tpp_link_serial_options *o = NULL;
    tpp_host_pty_config cfg = {0u, NULL, 0u};
    uint32_t flags = 0u;
    int32_t rc = conn == NULL ? TPP_LINK_E_INVALID_ARGUMENT : options_of(options, &o);
    if (rc == TPP_LINK_OK) {
        rc = facts(o, &cfg.mtu, &flags);
    }
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    cfg.tx_buf = conn->line;
    cfg.tx_cap = conn->line_cap;
    tpp_host_pty *p = (tpp_host_pty *)(void *)conn->slot.bytes;
    rc = path != NULL ? open_device(p, &cfg, path, o->os_error)
                      : tpp_host_pty_use(p, &cfg, fd);
    if (rc == TPP_LINK_OK) {
        tpp_link_transport_ops ops;
        rc = tpp_host_pty_ops(p, &ops);
        if (rc == TPP_LINK_OK) {
            tpp_link_conn_bind(conn, &ops, close_slot, path != NULL);
            tpp_host_pty_set_wake(p, wake_of(o));
            tpp_link_conn_hook(conn, &kHooks);
        } else if (path != NULL) {
            tpp_host_pty_close(p);
        }
    }
    if (rc != TPP_LINK_OK) {
        memset(conn->slot.bytes, 0, sizeof conn->slot.bytes);
    }
    return rc;
}

/** Both factories: begin, attach, finish. @param conn the conn to make @param path the
 * device to open, or NULL to use fd @param fd the open descriptor, when path is NULL
 * @param options the options, or NULL @param config the link's config @param memory the
 * caller memory @param memory_len its bytes @return TPP_LINK_OK, or an error code */
static int32_t make(tpp_link_conn *conn, const char *path, int fd,
                    const tpp_link_serial_options *options, const tpp_link_config *config,
                    void *memory, uint32_t memory_len) {
    const tpp_link_serial_options *o = NULL;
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
    rc = tpp_link_serial_attach(conn, path, fd, o);
    return rc != TPP_LINK_OK ? tpp_link_conn_fail(conn, rc, o->missing, 0u, NULL, 0)
                             : tpp_link_conn_finish(conn);
}

int32_t tpp_link_serial_connect(tpp_link_conn *conn, const char *path,
                                const tpp_link_serial_options *options,
                                const tpp_link_config *config, void *memory,
                                uint32_t memory_len) {
    return make(conn, path, -1, options, config, memory,
                memory_len); /* no path: the descriptor -1 is refused */
}

int32_t tpp_link_serial_use(tpp_link_conn *conn, int fd,
                            const tpp_link_serial_options *options,
                            const tpp_link_config *config, void *memory,
                            uint32_t memory_len) {
    return make(conn, NULL, fd, options, config, memory, memory_len);
}
