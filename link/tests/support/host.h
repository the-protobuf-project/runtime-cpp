// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/support/host.h Helpers shared by the host transport tests: guarded
 * buffers, test units and a small deterministic generator. @ingroup link_tests */
#ifndef HOST_TESTING_SUPPORT_H_
#define HOST_TESTING_SUPPORT_H_

#include <fcntl.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>

#include <cstddef>
#include <unistd.h>

#include <cstdint>
#include <string>
#include <vector>

namespace host_test {

using Bytes = std::vector<std::uint8_t>;  ///< Byte vector.

// A buffer with canary bytes on both sides: intact() is false when anything wrote outside
// the inner part.
class Guarded {  ///< A buffer with canary bytes around it.
 public:
  /// Make a buffer of n usable bytes.
  explicit Guarded(std::size_t n) : buf_(n + 2 * kPad, kCanary), n_(n) {}
  /// The usable bytes.
  std::uint8_t* data() {
    return buf_.data() + kPad;
  }
  /// Their count.
  std::size_t size() const {
    return n_;
  }
  /// Copy the first len bytes.
  Bytes Copy(std::size_t len) const {
    return Bytes(buf_.begin() + kPad,
                 buf_.begin() + kPad + static_cast<std::ptrdiff_t>(len));
  }
  bool intact() const {  ///< False when a canary changed.
    for (std::size_t i = 0; i < kPad; i++) {
      if (buf_[i] != kCanary || buf_[kPad + n_ + i] != kCanary) {
        return false;
      }
    }
    return true;
  }

 private:
  static constexpr std::size_t kPad = 16;        ///< Canary width.
  static constexpr std::uint8_t kCanary = 0xA5;  ///< Canary value.
  Bytes buf_;                                    ///< Storage with canaries.
  std::size_t n_;                                ///< Usable size.
};

// A unit of len >= 4 bytes: the id (little endian), then bytes that depend on the id and
// the position.
/// A test unit: id then derived bytes.
inline Bytes MakeUnit(std::uint32_t id, std::size_t len) {
  Bytes u(len);
  for (std::size_t i = 0; i < len; i++) {
    u[i] = i < 4 ? static_cast<std::uint8_t>(id >> (8 * i))
                 : static_cast<std::uint8_t>(id * 31U + i * 7U);
  }
  return u;
}

// The id of a unit made by MakeUnit (its first four bytes).
inline std::uint32_t UnitId(const Bytes& u) {  ///< The id of a unit.
  std::uint32_t id = 0;
  for (std::size_t i = 0; i < 4 && i < u.size(); i++) {
    id |= static_cast<std::uint32_t>(u[i]) << (8 * i);
  }
  return id;
}

// How many of the descriptors 0..1023 are open: the count before and after a call shows
// that it leaked none.
inline int OpenDescriptors() {  ///< Count the open descriptors.
  int n = 0;
  for (int fd = 0; fd < 1024; fd++) {
    n += fcntl(fd, F_GETFD) != -1 ? 1 : 0;
  }
  return n;
}

// A non-blocking datagram socket connected to 127.0.0.1:port, the caller's own (a
// factory's use borrows it); -1 when the system refuses.
/// Make the socket; the caller closes it.
inline int ConnectedUdpSocket(std::uint16_t port) {
  const int fd = socket(AF_INET, SOCK_DGRAM, 0);
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (fd >= 0 && (fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK) != 0 ||
                  connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0)) {
    close(fd);
    return -1;
  }
  return fd;
}

// The first IPv4 address of this machine that is up and not on the loopback interface, as
// text; empty when there is none.
inline std::string NonLoopbackAddress() {  ///< Look it up.
  std::string found;
  ifaddrs* all = nullptr;
  if (getifaddrs(&all) != 0) {
    return found;
  }
  for (const ifaddrs* i = all; i != nullptr && found.empty(); i = i->ifa_next) {
    if (i->ifa_addr == nullptr || i->ifa_addr->sa_family != AF_INET ||
        (i->ifa_flags & IFF_LOOPBACK) != 0 || (i->ifa_flags & IFF_UP) == 0) {
      continue;
    }
    char text[INET_ADDRSTRLEN] = {};
    inet_ntop(AF_INET, &reinterpret_cast<const sockaddr_in*>(i->ifa_addr)->sin_addr, text,
              sizeof text);
    found = text;
  }
  freeifaddrs(all);
  return found;
}

// The local IPv4 address of a socket as text (what bind or connect left it with); empty
// when it has none.
inline std::string LocalAddressOf(int fd) {  ///< Ask the socket.
  sockaddr_in a = {};
  socklen_t n = sizeof a;
  char text[INET_ADDRSTRLEN] = {};
  if (getsockname(fd, reinterpret_cast<sockaddr*>(&a), &n) != 0 ||
      a.sin_family != AF_INET) {
    return {};
  }
  inet_ntop(AF_INET, &a.sin_addr, text, sizeof text);
  return text;
}

// xorshift64: the same numbers on every platform.
class Rng {  ///< Deterministic generator.
 public:
  explicit Rng(std::uint64_t seed) : s_(seed != 0 ? seed : 1) {}  ///< Seed it.
  std::uint32_t Next() {                                          ///< Next 32 bits.
    s_ ^= s_ << 13;
    s_ ^= s_ >> 7;
    s_ ^= s_ << 17;
    return static_cast<std::uint32_t>(s_ >> 16);
  }
  /// A value below n.
  std::uint32_t Below(std::uint32_t n) {
    return Next() % n;
  }

 private:
  std::uint64_t s_;  ///< State.
};

}  // namespace host_test

#endif  // HOST_TESTING_SUPPORT_H_
