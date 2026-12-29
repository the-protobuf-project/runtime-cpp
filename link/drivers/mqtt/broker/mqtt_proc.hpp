/** @file link/drivers/mqtt/broker/mqtt_proc.hpp The processes and the relay of the tests of the MQTT driver against a real broker on 127.0.0.1: the broker program is the one named by TPP_MQTT_BROKER. Not shipped. @ingroup link_mqtt */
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

#ifndef MSG_NOSIGNAL  // Apple has SO_NOSIGPIPE of the socket instead (Relay::Accept)
#define MSG_NOSIGNAL 0
#endif
namespace mqtt_test {

/// A free port of 127.0.0.1 (bound and closed again), for a listener that is started and restarted by number.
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

/// The broker program as a child process; flags are its command line switches. Start waits for its LISTENING line.
class Broker {
 public:
  /// The path in TPP_MQTT_BROKER, or an empty string when it is not set.
  static std::string Path() { return std::getenv("TPP_MQTT_BROKER") != nullptr ? std::getenv("TPP_MQTT_BROKER") : ""; }
  /// Starts the broker on port with the flags; true when it listens.
  bool Start(int port, const std::vector<std::string>& flags = {}) {
    int p[2];
    if (pipe(p) != 0) return false;
    pid_ = fork();
    if (pid_ == 0) {
      dup2(p[1], 1);
      close(p[0]);
      std::vector<std::string> args = {Path(), "-addr", "127.0.0.1:" + std::to_string(port)};
      args.insert(args.end(), flags.begin(), flags.end());
      std::vector<char*> argv;
      for (auto& a : args) argv.push_back(a.data());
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
      if (n <= 0) break;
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
  ~Broker() { Kill(); }

 private:
  /// The process, or -1.
  pid_t pid_ = -1;
};

/// A TCP relay on 127.0.0.1 to the broker's port: it forwards both ways, keeps a copy of every byte, and cuts every connection on request.
class Relay {
 public:
  /// Listens on a port of its own and forwards to upstream.
  explicit Relay(int upstream) : upstream_(upstream) {
    listener_ = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(listener_, reinterpret_cast<sockaddr*>(&a), sizeof a);
    listen(listener_, 8);
    socklen_t n = sizeof a;
    getsockname(listener_, reinterpret_cast<sockaddr*>(&a), &n);
    port = ntohs(a.sin_port);
    thread_ = std::thread([this] { Loop(); });
  }
  /// Stops the thread and closes everything.
  ~Relay() {
    stop_ = true;
    thread_.join();
    close(listener_);
  }
  /// The port that clients connect to.
  int port = 0;
  /// Ends every connection now.
  void Cut() { cut_ = true; }
  /// The connections that were cut, and the bytes that crossed in each direction (clients to broker, then back) as one string of both.
  std::uint64_t cuts() const { return cuts_; }
  /// A copy of all the bytes that crossed the relay.
  std::string Captured() {
    std::lock_guard<std::mutex> l(mu_);
    return seen_;
  }

 private:
  /// One connection: the client's socket and the broker's.
  struct Pair {
    /// The client's socket and the broker's.
    int c, u;
  };
  /// The loop of the thread: accepts, forwards, cuts.
  void Loop() {
    std::vector<Pair> pairs;
    while (!stop_) {
      std::vector<pollfd> pf = {{listener_, POLLIN, 0}};
      for (auto& p : pairs) pf.push_back({p.c, POLLIN, 0}), pf.push_back({p.u, POLLIN, 0});
      poll(pf.data(), static_cast<nfds_t>(pf.size()), 20);
      if (cut_.exchange(false)) {
        for (auto& p : pairs) close(p.c), close(p.u), cuts_++;
        pairs.clear();
        continue;
      }
      if (pf[0].revents & POLLIN) Accept(&pairs);
      for (size_t i = 0; i < pairs.size(); i++) {
        const bool bad = (pf.size() > 2 * i + 2) && (Forward(pf[2 * i + 1], pairs[i].u, true) || Forward(pf[2 * i + 2], pairs[i].c, false));
        if (bad) {
          close(pairs[i].c), close(pairs[i].u);
          pairs.erase(pairs.begin() + static_cast<long>(i--));
          pf.erase(pf.begin() + static_cast<long>(2 * i + 3), pf.begin() + static_cast<long>(2 * i + 5));
        }
      }
    }
    for (auto& p : pairs) close(p.c), close(p.u);
  }
  /// A client came: the connection to the broker, or none (the broker is down: the client is dropped).
  void Accept(std::vector<Pair>* pairs) {
    const int c = accept(listener_, nullptr, nullptr);
    const int u = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<uint16_t>(upstream_));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (c < 0 || connect(u, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
      close(c), close(u);
      return;
    }
    const int one = 1;
    for (int s : {c, u}) setsockopt(s, IPPROTO_TCP, 1 /* TCP_NODELAY */, &one, sizeof one);
#ifdef SO_NOSIGPIPE
    for (int s : {c, u}) setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
    pairs->push_back({c, u});
  }
  /// Moves what is readable on one side to the other; true when the connection is over.
  bool Forward(const pollfd& from, int to, bool) {
    if (!(from.revents & (POLLIN | POLLHUP | POLLERR))) return false;
    char b[8192];
    const ssize_t n = recv(from.fd, b, sizeof b, 0);
    if (n <= 0) return true;
    { std::lock_guard<std::mutex> l(mu_); seen_.append(b, static_cast<size_t>(n)); }
    for (ssize_t at = 0; at < n;) {
      const ssize_t w = send(to, b + at, static_cast<size_t>(n - at), MSG_NOSIGNAL);  // a closed connection is an error, not SIGPIPE
      if (w <= 0) return true;
      at += w;
    }
    return false;
  }
  /// The broker's port, the listener, the thread, and the flags.
  int upstream_, listener_;
  /// The thread of the loop.
  std::thread thread_;
  /// Stop asked; cut asked.
  std::atomic<bool> stop_{false}, cut_{false};
  /// The connections that were cut.
  std::atomic<std::uint64_t> cuts_{0};
  /// The copy of the bytes, and its lock.
  std::string seen_;
  /// The lock of the copy.
  std::mutex mu_;
};

}  // namespace mqtt_test

#endif  // TPP_LINK_DRIVERS_MQTT_MQTT_PROC_HPP_