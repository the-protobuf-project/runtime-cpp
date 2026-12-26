/**
 * @file pty.h
 * A serial line over a pseudo-terminal (posix_openpt), as a transport (api.md section 7). One end is the master side
 * (tpp_host_pty_open_master, which also gives the device path); the other end opens that path
 * (tpp_host_pty_open_device) and is any program that can open a tty, a second Link included. Both are raw (8 bits,
 * no echo, no translation) and non-blocking. Facts stated: ORDERED only. It is a byte stream with arbitrary
 * chunking (no BOUNDARIES), and a serial line may lose or flip bytes (no INTEGRITY, no RELIABLE).
 * send is all or nothing: the unit is copied into the caller's tx buffer (WOULD_BLOCK when it does not fit) and
 * written as the line takes it; receive and flush keep writing. The master keeps the slave open, so it never sees a
 * hang-up before the peer attaches. No allocation; caller memory only.
 */
#ifndef TPP_HOST_PTY_PTY_H_
#define TPP_HOST_PTY_PTY_H_

#include <stdint.h>

#include "tpp/link/transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The default unit size stated when the configuration gives 0. */
#define TPP_HOST_PTY_DEFAULT_MTU 128u

/** What the caller gives: the packet size stated and the memory for bytes accepted but not yet written. */
typedef struct tpp_host_pty_config {
    uint32_t mtu;                /* 0 = TPP_HOST_PTY_DEFAULT_MTU, else at least 20 */
    uint8_t *tx_buf;             /* holds accepted bytes; send takes at most tx_cap bytes at a time */
    uint32_t tx_cap;             /* at least the largest framed unit (tpp_link_wire_unit_size) */
} tpp_host_pty_config;

/** One end of the line. last_errno is the errno of the last real failure; hangup is set when the other side is gone. */
typedef struct tpp_host_pty {
    int fd;                      /* master or device; -1 when closed */
    int slave_fd;                /* kept open by the master side; -1 otherwise */
    uint32_t mtu;
    uint8_t *tx;
    uint32_t tx_cap, tx_off, tx_len;
    int last_errno;
    int hangup;
} tpp_host_pty;

/** Create a pty, make it raw, and copy the slave device path into name (name_cap bytes, NUL included). */
int32_t tpp_host_pty_open_master(tpp_host_pty *p, const tpp_host_pty_config *cfg, char *name, uint32_t name_cap);

/** Open a tty device (the path of a master's slave, or a real serial port) raw and non-blocking. */
int32_t tpp_host_pty_open_device(tpp_host_pty *p, const tpp_host_pty_config *cfg, const char *path);

/** Write what the line takes of the accepted bytes. OK even when some remain (see tpp_host_pty_pending). */
int32_t tpp_host_pty_flush(tpp_host_pty *p);

/** Bytes accepted by send and not yet written to the line. */
uint32_t tpp_host_pty_pending(const tpp_host_pty *p);

/** Close both descriptors (safe to call twice). Bytes still pending are lost. */
void tpp_host_pty_close(tpp_host_pty *p);

/** Fill out with send, receive and the facts (user = p). BAD_STATE when not open. */
int32_t tpp_host_pty_ops(tpp_host_pty *p, tpp_link_transport_ops *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_PTY_PTY_H_ */
