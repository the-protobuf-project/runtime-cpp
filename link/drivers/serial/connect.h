// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/serial/connect.h
 * The factories of the serial driver (api.md section 1.4): connect opens a tty device by
 * its path, makes it raw and non-blocking, and owns it; use borrows an open descriptor of
 * a tty (a pty master, a UART) and never closes it or changes its modes. The facts stated
 * are ORDERED only, so Link frames the byte stream (the Limits of a C++ link need stream
 * = true). The unit size stated is options->mtu (default TPP_HOST_PTY_DEFAULT_MTU, which
 * is also the largest config->mtu): a unit size outside 20..65535, a config->mtu above
 * it, or a required bit the line lacks (RELIABLE) is UNSUPPORTED. Options of the release
 * before wake_signal (a struct_size from TPP_LINK_SERIAL_OPTIONS_SIZE_1_2 up) are taken
 * and read wake_signal as NULL. The nonce source is config->nonce, or the board's source
 * (TPP_BOARD_NONCE of its board.h: on a computer the operating system's generator) when
 * the configuration gives none.
 * @ingroup link_serial */
#ifndef TPP_LINK_SERIAL_CONNECT_H_
#define TPP_LINK_SERIAL_CONNECT_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"
#include "link/drivers/serial/pty.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What the application chooses for a serial line. NULL options are the defaults. Write
 * TPP_LINK_HEAD(tpp_link_serial_options) first. */
typedef struct tpp_link_serial_options {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< sizeof and TPP_LINK_ABI_VERSION, written by the caller */ /** @} */
    /** @{ */ uint32_t mtu, reserved;
    /**< the unit size stated, 0 = TPP_HOST_PTY_DEFAULT_MTU; zero */ /** @} */
    /// NULL, or receives the TPP_LINK_T_* bits that were required and are missing (0
    /// otherwise)
    uint32_t *missing;
    int *os_error; /**< NULL, or receives errno when the result is TPP_LINK_E_IO */
    /// ABI 1.3: NULL, or the application's initialised signal that tpp_link_conn_wake
    /// wakes and the wait sleeps on, for a UART port with none of its own (api.md
    /// section 7.2); a struct_size below 1.3 reads NULL
    tpp_os_signal *wake_signal;
} tpp_link_serial_options;

/** The size of tpp_link_serial_options before ABI 1.3 (without wake_signal): a
 * struct_size from here upwards is taken, and a field beyond the struct_size reads as
 * zero. */
#define TPP_LINK_SERIAL_OPTIONS_SIZE_1_2 (sizeof(void *) == 8u ? 32u : 24u)

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_serial_options) == 40,
                       "serial options are 40 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_serial_options) == 28,
                       "serial options are 28 bytes on 32 bits");
#endif

/**
 * Open the tty device at path, raw and non-blocking, and join it to a link in memory. The
 conn owns the descriptor.
 * OK; INVALID_ARGUMENT (null, bad configuration, memory not aligned); ABI_MISMATCH;
 BUFFER_TOO_SMALL; UNSUPPORTED; IO (the device cannot be opened or
 * set up: options->os_error gets errno). On any failure nothing stays open and conn is
 zeroed.
 @param conn receives the connection @param path the path of the tty device @param options
 the options @param config the configuration @param memory the caller memory,
 tpp_link_conn_memory_size bytes @param memory_len the bytes at memory @return
 TPP_LINK_OK, or an error code as above */
int32_t tpp_link_serial_connect(tpp_link_conn *conn, const char *path,
                                const tpp_link_serial_options *options,
                                const tpp_link_config *config, void *memory,
                                uint32_t memory_len);

/** As connect, over an open non-blocking tty descriptor of the caller's (else
 * INVALID_ARGUMENT). The conn never closes it. @param conn receives the connection
 * @param fd an open non-blocking tty descriptor @param options the options @param config
 * the configuration @param memory the caller memory, tpp_link_conn_memory_size bytes
 * @param memory_len the bytes at memory @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_serial_use(tpp_link_conn *conn, int fd,
                            const tpp_link_serial_options *options,
                            const tpp_link_config *config, void *memory,
                            uint32_t memory_len);

/** The transport half of the factories, for the C++ ones (see tpp_link_udp_attach): path
 * non-NULL opens and owns, else fd is borrowed. conn->line must be set. @param conn the
 * conn that tpp_link_conn_begin made @param path the path to open, or NULL @param fd the
 * descriptor to borrow when path is NULL @param options the options @return the transport
 * half of the factories, for the C++ ones (see tpp_link_udp_attach) */
int32_t tpp_link_serial_attach(tpp_link_conn *conn, const char *path, int fd,
                               const tpp_link_serial_options *options);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_SERIAL_CONNECT_H_ */
