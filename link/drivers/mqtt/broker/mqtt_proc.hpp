// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/broker/mqtt_proc.hpp The processes and the relay of the tests
 * of the MQTT driver against a real broker on 127.0.0.1: the broker program is the one
 * named by TPP_MQTT_BROKER. Not shipped. @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_MQTT_PROC_HPP_
#define TPP_LINK_DRIVERS_MQTT_MQTT_PROC_HPP_

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "link/drivers/mqtt/broker/mqtt_relay.hpp"

#ifndef MSG_NOSIGNAL  // Apple has SO_NOSIGPIPE of the socket instead (Relay::Accept)
#define MSG_NOSIGNAL 0
#endif
namespace mqtt_test {

/// A free port of 127.0.0.1 (bound and closed again), for a listener that is started and
/// restarted by number.
inline int FreePort() {
  const int s = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a = {};
  a.sin_family = AF_INET;
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a);
  socklen_t n = sizeof a;
  getsockname(s, reinterpret_cast<sockaddr*>(&a), &n);
  close(s);
  return ntohs(a.sin_port);
}

/// The broker program as a child process; flags are its command line switches. Start
/// waits for its LISTENING line.
class Broker {
 public:
  /// The path in TPP_MQTT_BROKER, or an empty string when it is not set.
  static std::string Path() {
    return std::getenv("TPP_MQTT_BROKER") != nullptr ? std::getenv("TPP_MQTT_BROKER")
                                                     : "";
  }
  /// Starts the broker on port with the flags; true when it listens.
  bool Start(int port, const std::vector<std::string>& flags = {}) {
    int p[2];
    if (pipe(p) != 0) {
      return false;
    }
    pid_ = fork();
    if (pid_ == 0) {
      dup2(p[1], 1);
      close(p[0]);
      std::vector<std::string> args = {Path(), "-addr",
                                       "127.0.0.1:" + std::to_string(port)};
      args.insert(args.end(), flags.begin(), flags.end());
      std::vector<char*> argv;
      for (auto& a : args) {
        argv.push_back(a.data());
      }
      argv.push_back(nullptr);
      execv(argv[0], argv.data());
      _exit(127);
    }
    close(p[1]);
    std::string line;
    pollfd pf = {p[0], POLLIN, 0};
    while (line.find("LISTENING") == std::string::npos && poll(&pf, 1, 5000) == 1) {
      char c[64];
      const ssize_t n = read(p[0], c, sizeof c);
      if (n <= 0) {
        break;
      }
      line.append(c, static_cast<size_t>(n));
    }
    close(p[0]);
    return line.find("LISTENING") != std::string::npos;
  }
  /// Stops the child (SIGKILL: the connections end as they do when a broker dies).
  void Kill() {
    if (pid_ > 0) {
      kill(pid_, SIGKILL);
      waitpid(pid_, nullptr, 0);
      pid_ = -1;
    }
  }
  /// Stops the child when the object goes.
  ~Broker() {
    Kill();
  }

 private:
  /// The process, or -1.
  pid_t pid_ = -1;
};

}  // namespace mqtt_test

#endif  // TPP_LINK_DRIVERS_MQTT_MQTT_PROC_HPP_