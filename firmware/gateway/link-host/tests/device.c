/* The device of the tests, on Link's C core: "device" makes a pseudo-terminal, prints its path, and answers on it until its input ends. A line of input changes it: "mute"
 * stops it (as a board that hangs), "talk" lets it go on. Its methods: 32 sends the bytes back, 33 never answers, 34 says how often 33 was asked, 35 refuses with status 9. */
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

static const uint32_t kDigests[5] = {0u, 0x11111111u, 0x22222222u, 0x33333333u, 0x44444444u};
static const uint8_t kCodecs[1] = {TPP_LINK_CODEC_PROTOBUF};
static uint8_t asked; /* how often method 33 came */
static uint64_t now;

/* A call arrived. */
static int32_t OnRequest(void *user, const tpp_link_request *r) {
  (void)user;
  if (r->id == 32u) return tpp_link_reply(r->link, r->call_id, 0, r->payload, r->payload_len, now);
  if (r->id == 34u) return tpp_link_reply(r->link, r->call_id, 0, &asked, 1u, now);
  if (r->id == 35u) return tpp_link_reply(r->link, r->call_id, 9, NULL, 0u, now);
  asked++;
  return TPP_LINK_OK;
}

/* A pseudo-terminal: returns the master, raw and not blocking, with the slave held open, and writes the path of the slave to name. */
static int Pty(char *name, size_t cap) {
  int fd = posix_openpt(O_RDWR | O_NOCTTY);
  if (fd < 0 || grantpt(fd) != 0 || unlockpt(fd) != 0) exit(1);
  snprintf(name, cap, "%s", ptsname(fd));
  int slave = open(name, O_RDWR | O_NOCTTY);
  struct termios t;
  if (slave < 0 || tcgetattr(slave, &t) != 0) exit(1);
  cfmakeraw(&t);
  tcsetattr(slave, TCSANOW, &t);
  fcntl(fd, F_SETFL, O_NONBLOCK);
  return fd;
}

/* Copies what is there from one side of the wire to the other. */
static void Copy(int in, int out) {
  char buf[512];
  ssize_t n = read(in, buf, sizeof buf);
  if (n > 0) (void)!write(out, buf, (size_t)n);
}

int main(void) {
  char host[128], own[128], line[32];
  int a = Pty(host, sizeof host), b = Pty(own, sizeof own), mute = 0;
  static uint64_t memory[4096];
  tpp_link_conn conn;
  const tpp_link_config config = {TPP_LINK_HEAD(tpp_link_config), .names_prefix_digests = kDigests, .codecs = kCodecs, .on_request = OnRequest,
                                  .transport_flags = TPP_LINK_T_ORDERED, .max_packet = 244, .mtu = 244, .channels = 3, .max_message = 300, .names_count = 4,
                                  .names_digest = kDigests[4], .schema_digest = 7, .codecs_len = 1};
  const tpp_link_serial_options options = {TPP_LINK_HEAD(tpp_link_serial_options), .mtu = 244};
  int32_t code = tpp_link_serial_connect(&conn, own, &options, &config, memory, sizeof memory);
  if (code != TPP_LINK_OK) return fprintf(stderr, "device: Link says %d\n", (int)code), 1;
  printf("%s\n", host);
  fflush(stdout);
  for (struct pollfd in = {0, POLLIN, 0};;) {
    if (poll(&in, 1, 1) > 0) {
      ssize_t n = read(0, line, sizeof line - 1);
      if (n <= 0) break;
      line[n] = 0;
      mute = strncmp(line, "mute", 4) == 0;
    }
    if (mute) continue;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    now = (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
    Copy(a, b);
    (void)tpp_link_conn_step(&conn, now, NULL);
    Copy(b, a);
  }
  tpp_link_conn_close(&conn);
  Copy(b, a);
  return 0;
}
