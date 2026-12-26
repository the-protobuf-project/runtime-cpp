/* The factories of the serial driver; see connect.h. */
#define _POSIX_C_SOURCE 200809L
#include "link/drivers/serial/connect.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <termios.h>

#include "link/drivers/shared/nonce.h"

TPP_LINK_STATIC_ASSERT(sizeof(tpp_host_pty) <= TPP_LINK_CONN_SLOT_BYTES, "the state of the serial driver fits the slot of a conn");

/* The defaults: what NULL options mean. */
static const tpp_link_serial_options kDefaults = {sizeof(tpp_link_serial_options), TPP_LINK_ABI_VERSION, 0u, 0u, NULL, NULL};

/* The options to use: the given ones or the defaults; ABI_MISMATCH for a struct that is too small. */
static int32_t options_of(const tpp_link_serial_options *given, const tpp_link_serial_options **out) {
    *out = given != NULL ? given : &kDefaults;
    if ((*out)->struct_size < sizeof **out) {
        return TPP_LINK_E_ABI_MISMATCH;
    }
    if ((*out)->missing != NULL) {
        *(*out)->missing = 0u; /* the bits that are missing: none, unless UNSUPPORTED says which */
    }
    return TPP_LINK_OK;
}

/* The unit size and the facts that a serial line states; UNSUPPORTED for a unit size outside 20..65535. */
static int32_t facts(const tpp_link_serial_options *o, uint32_t *mtu, uint32_t *flags) {
    *mtu = o->mtu == 0u ? TPP_HOST_PTY_DEFAULT_MTU : o->mtu;
    *flags = TPP_LINK_T_ORDERED;
    return (*mtu < 20u || *mtu > 65535u) ? TPP_LINK_E_UNSUPPORTED : TPP_LINK_OK;
}

/* Close the descriptor in the slot (the close of a conn that owns it). */
static void close_slot(void *state) {
    tpp_host_pty_close((tpp_host_pty *)state);
}

/* Open the device in p; the operating system's refusal is IO, with its errno in *os_error. */
static int32_t open_device(tpp_host_pty *p, const tpp_host_pty_config *cfg, const char *path, int *os_error) {
    int32_t rc = tpp_host_pty_open_device(p, cfg, path);
    if (rc == TPP_LINK_E_BAD_STATE) {
        if (os_error != NULL) {
            *os_error = p->last_errno;
        }
        rc = TPP_LINK_E_IO;
    }
    return rc;
}

/* Take an open descriptor of the caller's: a tty in non-blocking mode. Its modes are left as they are. */
static int32_t borrow(tpp_host_pty *p, const tpp_host_pty_config *cfg, int fd) {
    struct termios t;
    int fl = fd < 0 ? -1 : fcntl(fd, F_GETFL, 0);
    if (fl < 0 || (fl & O_NONBLOCK) == 0 || tcgetattr(fd, &t) != 0 || cfg->tx_buf == NULL || cfg->tx_cap == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(p, 0, sizeof *p);
    p->fd = fd;
    p->slave_fd = -1;
    p->mtu = cfg->mtu;
    p->tx = cfg->tx_buf;
    p->tx_cap = cfg->tx_cap;
    return TPP_LINK_OK;
}

int32_t tpp_link_serial_attach(tpp_link_conn *conn, const char *path, int fd, const tpp_link_serial_options *options) {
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
    rc = path != NULL ? open_device(p, &cfg, path, o->os_error) : borrow(p, &cfg, fd);
    if (rc == TPP_LINK_OK) {
        tpp_link_transport_ops ops;
        rc = tpp_host_pty_ops(p, &ops);
        if (rc == TPP_LINK_OK) {
            tpp_link_conn_bind(conn, &ops, close_slot, path != NULL);
        } else if (path != NULL) {
            tpp_host_pty_close(p);
        }
    }
    if (rc != TPP_LINK_OK) {
        memset(conn->slot.bytes, 0, sizeof conn->slot.bytes);
    }
    return rc;
}

/* Both factories: begin, attach, finish. */
static int32_t make(tpp_link_conn *conn, const char *path, int fd, const tpp_link_serial_options *options, const tpp_link_config *config, void *memory,
                    uint32_t memory_len) {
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
    rc = tpp_link_conn_begin(conn, config, mtu, flags, tpp_host_nonce, &lacking, memory, memory_len);
    if (rc != TPP_LINK_OK) {
        if (o->missing != NULL) {
            *o->missing = lacking;
        }
        return rc;
    }
    rc = tpp_link_serial_attach(conn, path, fd, o);
    return rc != TPP_LINK_OK ? tpp_link_conn_fail(conn, rc, o->missing, 0u, NULL, 0) : tpp_link_conn_finish(conn);
}

int32_t tpp_link_serial_connect(tpp_link_conn *conn, const char *path, const tpp_link_serial_options *options, const tpp_link_config *config, void *memory,
                                uint32_t memory_len) {
    return make(conn, path, -1, options, config, memory, memory_len); /* no path: the descriptor -1 is refused */
}

int32_t tpp_link_serial_use(tpp_link_conn *conn, int fd, const tpp_link_serial_options *options, const tpp_link_config *config, void *memory,
                            uint32_t memory_len) {
    return make(conn, NULL, fd, options, config, memory, memory_len);
}
