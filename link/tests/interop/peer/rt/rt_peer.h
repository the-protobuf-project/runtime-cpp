// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/rt/rt_peer.h The real-time peer: "linkpeer 1, real-time
 * profile" (docs/interop.md section 6). It owns its UDP socket, its monotonic clock and
 * its send loop; the orchestrator owns the traffic. Commands arrive on stdin, every event
 * is printed at once on stdout. @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_RT_PEER_H_
#define TPP_HOST_INTEROP_RT_PEER_H_

#include <chrono>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "link/tests/badlink/badlink.h"
#include "link/tests/interop/peer/peer_link.h"
#include "link/tests/interop/peer/peer_parse.h"
#include "link/drivers/shared/pump.h"
#include "link/tests/soak/profile.h"
#include "link/drivers/can/can.h"
#include "link/drivers/udp/udp.h"
#include "link/platforms/stacks/can/udp/udp.h"

namespace tpp_interop {

/// What "peer [--fault F] [--key HEX64 [--key-id N]] --udp LOCAL_PORT PEER_PORT [--bad
/// PROFILE]" or "... --can-udp LOCAL_PORT PEER_PORT [--fd]" was given.
struct RtArgs {
  /// The port this peer binds and the port of the other peer (both on 127.0.0.1).
  std::uint32_t local = 0, peer = 0;
  /// The bad link of the sending direction; null = a plain socket.
  const tpp_soak::Profile* bad = nullptr;
  /// The fault to inject (the tests that must fail).
  Fault fault = Fault::kNone;
  /// True with --can-udp: the units cross as CAN frames, one in each datagram (the CAN
  /// binding over the test-only UDP frame port); fd: --fd, CAN FD frames of 64 bytes with
  /// the bit rate switch.
  bool can = false, fd = false;
  /// The protection (--key, --key-id): a required side with that pre-shared key.
  PeerSecurity sec;
};

/// What a waiting command is.
enum class Op : std::uint8_t {
  kPublish,
  kCall,
  kPing,
  kCancel,
  kReply
};

/// A command the link has not taken yet (WOULD_BLOCK or NOT_OPEN): it waits in order and
/// is offered again.
struct Waiting {
  /// The command.
  Op op = Op::kPublish;
  /// True for an acknowledged publish.
  bool ack = false;
  /// Channel, message id, call deadline in ms, the orchestrator's tag, the call a reply
  /// answers, and its status.
  std::uint32_t chan = 0, id = 0, deadline = 0, tag = 0, call = 0, status = 0;
  /// The bytes.
  std::vector<std::uint8_t> payload;
};

/// The real-time peer.
class RtPeer {
 public:
  /// Takes the arguments.
  explicit RtPeer(const RtArgs& a);
  /// Prints the banner and serves commands until quit (or the end of stdin); the exit
  /// code.
  int Run();

 private:
  /// Milliseconds on the monotonic clock since this process began, plus 1000 (the link
  /// never sees 0).
  std::uint64_t Now() const;
  /// Writes one line and flushes it at once (the orchestrator may kill this process at
  /// any time).
  void Print(const std::string& line) const;
  /// The sink of the link's event lines.
  static void Emit(void* ctx, const std::string& line);
  /// Executes one command line.
  void OnLine(const std::string& line);
  /// The init command: link, socket, bad link, pump; then the transport comes up. False
  /// with a message on stdout.
  bool Init(const std::vector<std::uint64_t>& n);
  /// Queues a command and offers the queue.
  void Add(Waiting w);
  /// Offers the waiting commands: the head of each queue until one is refused with
  /// WOULD_BLOCK or NOT_OPEN.
  void Drain();
  /// Offers one command; true when it is finished (taken, refused for good, or void).
  bool Take(const Waiting& w);
  /// Q223: after close the link never opens again; ends w as a closed link does (see
  /// docs/interop.md section 6.2) and drops it.
  void EndClosed(const Waiting& w) const;
  /// True when a publish, call or ping with this tag still waits.
  bool Queued(std::uint32_t tag) const;
  /// Waits for stdin, the socket or the next timer, reads commands; true after quit or
  /// the end of stdin.
  bool Wait();
  /// The CAN mode (rt_can.cc): checks FLAGS (5), then makes the link with the CAN
  /// driver's factory over the UDP frame port; false with a message on stdout.
  bool InitCan(const LinkSetup& s);
  /// One round of the application loop in the CAN mode: steps the conn while the port
  /// still has frames to confirm (a frame goes out in each step); true when it stopped
  /// before it was done.
  bool StepCan();
  /// The descriptor that a wait watches: the UDP socket, or the socket of the frame port;
  /// -1 before init.
  int Fd() const;
  /// Prints the counters of the CAN binding on stderr (not on stdout: the grammar of the
  /// lines there has no place for them).
  void PrintCanCounters() const;

  /// The arguments.
  RtArgs a_;
  /// The start of this process.
  std::chrono::steady_clock::time_point t0_;
  /// The clock of the current round.
  std::uint64_t now_ = 0;
  /// True after init succeeded, and after quit.
  bool ready_ = false, quit_ = false;
  /// True after the close command: nothing opens again, every later publish, call and
  /// ping ends at once.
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
  /// The commands that wait for the link, first come first served: one queue per channel
  /// (0 = ping, 1..6 = the channel, 7 = cancel and reply, which do not hold up one
  /// another).
  std::deque<Waiting> lane_[8];
  /// The CAN mode: the conn of the driver, the frame port, the state of the link and its
  /// buffer, and the memory of the conn.
  tpp_link_conn conn_ = {};
  /// The frame port (UDP, test only).
  tpp_can port_ = {};
  /// The state of the CAN link.
  tpp_link_can_state can_ = {};
  /// The buffer of the CAN link, and the memory of the conn (8-byte units).
  std::vector<std::uint8_t> can_buf_;
  /// The memory of the conn.
  std::vector<std::uint64_t> conn_mem_;
  /// True when the last round of the CAN mode did not finish: the next wait does not
  /// sleep.
  bool more_ = false;
  /// Sessions lost at the last round (the replies that wait are void when it grows).
  std::uint32_t lost_seen_ = 0;
  /// The link. The last member, so that it closes first: it uses the memory and the ports
  /// above until then.
  PeerLink link_;
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_RT_PEER_H_
