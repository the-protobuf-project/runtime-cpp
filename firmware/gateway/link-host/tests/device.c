// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/gateway/link-host/tests/device.c The device of the tests, on Link's C
 * core: "device" makes a pseudo-terminal, prints its path, and answers on it until its
 * input ends. A line of input changes it: "mute" stops it (as a board that hangs), "talk"
 * lets it go on. Its methods: 32 sends the bytes back, 33 never answers, 34 says how
 * often 33 was asked, 35 refuses with status 9. Streams: 36 counts up to the byte of its
 * request, without end for 0; 37 adds up the first byte of each item; 38 sends each item
 * back; 39 says how many items 36 sent and how many calls were cancelled.
 * @ingroup fw_gateway */
#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE 1 /* cfmakeraw on macOS */
#define _DEFAULT_SOURCE 1  /* and on glibc */
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <tpp/link.h>
#include <unistd.h>

#include "link/drivers/serial/connect.h"

static const uint32_t kDigests[9] = {0u,          0x11111111u, 0x22222222u,
                                     0x33333333u, 0x44444444u, 0x55555555u,
                                     0x66666666u, 0x77777777u, 0x88888888u};
static const uint8_t kCodecs[1] = {TPP_LINK_CODEC_PROTOBUF};
static uint8_t asked; /* how often method 33 came */
static uint64_t now;
static uint32_t counting, adding, echoing; /* the calls of 36, 37 and 38 that run, or 0 */
static uint32_t
    ended; /* the call whose requests have ended and that has no answer yet, or 0 */
static uint32_t taken, owed; /* the call that items were just taken of, and how many */
static uint8_t next, last, seen[2],
    sum[2]; /* of 36; the answer of 39; that of 37: the sum and the number of items */

/* An item of a stream of requests arrived. */
static int32_t OnItem(void *user, const tpp_link_item *it) {
    (void)user;
    if (it->call_id == echoing) {
        int32_t code =
            tpp_link_send_ritem(it->link, echoing, it->payload, it->payload_len, now);
        if (code != TPP_LINK_OK) {
            return code;
        }
    } else {
        sum[0] = (uint8_t)(sum[0] + (it->payload_len > 0u ? it->payload[0] : 0u));
        sum[1]++;
    }
    taken = it->call_id, owed++; /* Link takes the word for it only after this returns */
    return TPP_LINK_OK;
}

/* The end of a stream of requests, or of a call that the caller gave up. */
static void OnEvent(void *user, const tpp_link_event *e) {
    (void)user;
    uint32_t call = (uint32_t)e->arg;
    if (e->code == TPP_LINK_EV_REQUEST_END) {
        ended = call;
    }
    if (e->code != TPP_LINK_EV_CALL_CANCELLED) {
        return;
    }
    seen[1]++;
    if (call == counting) {
        counting = 0;
    }
}

/* Sends the next numbers of 36, as far as the caller has room. */
static void Count(tpp_link *l) {
    while (counting != 0u) {
        uint8_t number = (uint8_t)(next + 1u);
        if (last != 0u && next == last) {
            if (tpp_link_reply(l, counting, 0, NULL, 0u, now) == TPP_LINK_OK) {
                counting = 0;
            }
            return;
        }
        if (tpp_link_send_ritem(l, counting, &number, 1u, now) != TPP_LINK_OK) {
            return;
        }
        next = number;
        seen[0]++;
    }
}

/* A call arrived. */
static int32_t OnRequest(void *user, const tpp_link_request *r) {
    (void)user;
    if (r->id == 32u) {
        return tpp_link_reply(r->link, r->call_id, 0, r->payload, r->payload_len, now);
    }
    if (r->id == 34u) {
        return tpp_link_reply(r->link, r->call_id, 0, &asked, 1u, now);
    }
    if (r->id == 35u) {
        return tpp_link_reply(r->link, r->call_id, 9, NULL, 0u, now);
    }
    if (r->id == 36u) {
        return counting = r->call_id, next = 0, last = r->payload[0], TPP_LINK_OK;
    }
    if (r->id == 37u) {
        return adding = r->call_id, sum[0] = sum[1] = 0, TPP_LINK_OK;
    }
    if (r->id == 38u) {
        return echoing = r->call_id, TPP_LINK_OK;
    }
    if (r->id == 39u) {
        return tpp_link_reply(r->link, r->call_id, 0, seen, 2u, now);
    }
    asked++;
    return TPP_LINK_OK;
}

/* A pseudo-terminal: returns the master, raw and not blocking, with the slave held open,
 * and writes the path of the slave to name. */
static int Pty(char *name, size_t cap) {
    int fd = posix_openpt(O_RDWR | O_NOCTTY);
    if (fd < 0 || grantpt(fd) != 0 || unlockpt(fd) != 0) {
        exit(1);
    }
    snprintf(name, cap, "%s", ptsname(fd));
    int slave = open(name, O_RDWR | O_NOCTTY);
    struct termios t;
    if (slave < 0 || tcgetattr(slave, &t) != 0) {
        exit(1);
    }
    cfmakeraw(&t);
    tcsetattr(slave, TCSANOW, &t);
    fcntl(fd, F_SETFL, O_NONBLOCK);
    return fd;
}

/* Copies what is there from one side of the wire to the other. */
static void Copy(int in, int out) {
    char buf[512];
    ssize_t n = read(in, buf, sizeof buf);
    if (n > 0) {
        (void)!write(out, buf, (size_t)n);
    }
}

/* Makes the two pseudo-terminals, prints the path of the host's one, and runs the device
 * until its input ends; 0, or 1 when Link cannot start. */
int main(void) {
    char host[128], own[128], line[32];
    int a = Pty(host, sizeof host), b = Pty(own, sizeof own), mute = 0;
    static uint64_t memory[8192];
    tpp_link_conn conn;
    const tpp_link_config config = {TPP_LINK_HEAD(tpp_link_config),
                                    .names_prefix_digests = kDigests,
                                    .codecs = kCodecs,
                                    .on_request = OnRequest,
                                    .transport_flags = TPP_LINK_T_ORDERED,
                                    .max_packet = 244,
                                    .mtu = 244,
                                    .channels = 3,
                                    .max_message = 300,
                                    .names_count = 8,
                                    .names_digest = kDigests[8],
                                    .schema_digest = 7,
                                    .codecs_len = 1,
                                    .on_event = OnEvent,
                                    .on_item = OnItem,
                                    .stream_window = 4};
    const tpp_link_serial_options options = {TPP_LINK_HEAD(tpp_link_serial_options),
                                             .mtu = 244};
    int32_t code =
        tpp_link_serial_connect(&conn, own, &options, &config, memory, sizeof memory);
    if (code != TPP_LINK_OK) {
        return fprintf(stderr, "device: Link says %d\n", (int)code), 1;
    }
    printf("%s\n", host);
    fflush(stdout);
    for (struct pollfd in = {0, POLLIN, 0};;) {
        if (poll(&in, 1, 1) > 0) {
            ssize_t n = read(0, line, sizeof line - 1);
            if (n <= 0) {
                break;
            }
            line[n] = 0;
            mute = strncmp(line, "mute", 4) == 0;
        }
        if (mute) {
            continue;
        }
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        now = (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
        Copy(a, b);
        (void)tpp_link_conn_step(&conn, now, NULL);
        for (; owed > 0u; owed--) {
            (void)tpp_link_consume(tpp_link_conn_link(&conn), TPP_LINK_SIDE_CALLEE, taken,
                                   1u, now);
        }
        /* Link may have no room for the answer now, so it is tried until it goes. */
        if (ended != 0u &&
            tpp_link_reply(tpp_link_conn_link(&conn), ended, 0,
                           ended == adding ? sum : NULL, ended == adding ? 2u : 0u,
                           now) != TPP_LINK_E_WOULD_BLOCK) {
            ended = 0;
        }
        Count(tpp_link_conn_link(&conn));
        Copy(b, a);
    }
    tpp_link_conn_close(&conn);
    Copy(b, a);
    return 0;
}
