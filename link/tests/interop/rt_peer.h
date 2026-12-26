// The real-time peer: "linkpeer 1, real-time profile" (docs/interop.md section 6). It owns its UDP socket, its monotonic clock and its send
// loop; the orchestrator owns the traffic. Commands arrive on stdin, every event is printed at once on stdout.
#ifndef TPP_HOST_INTEROP_RT_PEER_H_
#define TPP_HOST_INTEROP_RT_PEER_H_

#include <chrono>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "link/tests/badlink/badlink.h"
#include "link/tests/interop/peer_link.h"
#include "link/tests/interop/peer_parse.h"
#include "link/drivers/shared/pump.h"
#include "link/tests/soak/profile.h"
#include "link/drivers/udp/udp.h"

namespace tpp_interop {

/// What "peer [--fault F] --udp LOCAL_PORT PEER_PORT [--bad PROFILE]" was given.
struct RtArgs {
  /// The port this peer binds and the port of the other peer (both on 127.0.0.1).
  std::uint32_t local = 0, peer = 0;
  /// The bad link of the sending direction; null = a plain socket.
  const tpp_soak::Profile* bad = nullptr;
  /// The fault to inject (the tests that must fail).
  Fault fault = Fault::kNone;
};

/// What a waiting command is.
enum class Op : std::uint8_t { kPublish, kCall, kPing, kCancel, kReply };

/// A command the link has not taken yet (WOULD_BLOCK or NOT_OPEN): it waits in order and is offered again.
struct Waiting {
  /// The command.
  Op op = Op::kPublish;
  /// True for an acknowledged publish.
  bool ack = false;
  /// Channel, message id, call deadline in ms, the orchestrator's tag, the call a reply answers, and its status.
  std::uint32_t chan = 0, id = 0, deadline = 0, tag = 0, call = 0, status = 0;
  /// The bytes.
  std::vector<std::uint8_t> payload;
};

/// The real-time peer.
class RtPeer {
 public:
  /// Takes the arguments.
  explicit RtPeer(const RtArgs& a);
  /// Prints the banner and serves commands until quit (or the end of stdin); the exit code.
  int Run();

 private:
  /// Milliseconds on the monotonic clock since this process began, plus 1000 (the link never sees 0).
  std::uint64_t Now() const;
  /// Writes one line and flushes it at once (the orchestrator may kill this process at any time).
  void Print(const std::string& line) const;
  /// The sink of the link's event lines.
  static void Emit(void* ctx, const std::string& line);
  /// Executes one command line.
  void OnLine(const std::string& line);
  /// The init command: link, socket, bad link, pump; then the transport comes up. False with a message on stdout.
  bool Init(const std::vector<std::uint64_t>& n);
  /// Queues a command and offers the queue.
  void Add(Waiting w);
  /// Offers the waiting commands: the head of each queue until one is refused with WOULD_BLOCK or NOT_OPEN.
  void Drain();
  /// Offers one command; true when it is finished (taken, refused for good, or void).
  bool Take(const Waiting& w);
  /// Q223: after close the link never opens again; ends w as a closed link does (see docs/interop.md section 6.2) and drops it.
  void EndClosed(const Waiting& w) const;
  /// True when a publish, call or ping with this tag still waits.
  bool Queued(std::uint32_t tag) const;
  /// Waits for stdin, the socket or the next timer, reads commands; true after quit or the end of stdin.
  bool Wait();

  /// The arguments.
  RtArgs a_;
  /// The link.
  PeerLink link_;
  /// The start of this process.
  std::chrono::steady_clock::time_point t0_;
  /// The clock of the current round.
  std::uint64_t now_ = 0;
  /// True after init succeeded, and after quit.
  bool ready_ = false, quit_ = false;
  /// True after the close command: nothing opens again, every later publish, call and ping ends at once.
  bool closed_ = false;
  /// Bytes of stdin that do not make a line yet.
  std::string in_;
  /// The socket, the bad link, the pump.
  tpp_host_udp udp_ = {};
  /// The bad link.
  tpp_host_bad bad_ = {};
  /// The pump.
  tpp_host_pump pump_ = {};
  /// The operations of the socket and of the bad link.
  tpp_link_transport_ops inner_ = {}, ops_ = {};
  /// Slots of the bad link.
  std::vector<tpp_host_bad_slot> slots_;
  /// Bytes of the bad link, the transmit buffer and the receive buffer.
  std::vector<std::uint8_t> data_, tx_, rx_;
  /// The commands that wait for the link, first come first served: one queue per channel (0 = ping, 1..6 = the channel, 7 = cancel and
  /// reply, which do not hold up one another).
  std::deque<Waiting> lane_[8];
  /// Sessions lost at the last round (the replies that wait are void when it grows).
  std::uint32_t lost_seen_ = 0;
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_RT_PEER_H_
