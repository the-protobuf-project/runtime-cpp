// The UDP peer: link, socket, bad link, pump and the traffic of one role (the class behind peer_udp.h).
#ifndef TPP_HOST_INTEROP_UDP_PEER_H_
#define TPP_HOST_INTEROP_UDP_PEER_H_

#include <chrono>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "host/badlink/badlink.h"
#include "host/interop/feed.h"
#include "host/interop/peer_link.h"
#include "host/interop/udp_args.h"
#include "host/pump/pump.h"
#include "host/udp/udp.h"

namespace tpp_interop {

/// A reply that was refused with WOULD_BLOCK.
struct Owing {
  /// The call, its stream and its counter.
  std::uint32_t call, key, counter;
};

/// The UDP peer.
class UdpPeer {
 public:
  /// Takes the arguments.
  explicit UdpPeer(const UdpArgs& a);
  /// Runs until "quit" on stdin; the exit code.
  int Run();

 private:
  /// Opens the link, the socket, the bad link and the pump, and brings the link up.
  bool Setup();
  /// Milliseconds on the schedule's clock: the start, the time already gone before a restart, and the wall time since this process began.
  std::uint64_t Now() const;
  /// Writes one line with the time in front and flushes it (the orchestrator may kill this process at any time).
  void Print(const std::string& line) const;
  /// The sink of the link's lines; it also counts the results still to come.
  static void Emit(void* ctx, const std::string& line);
  /// A request arrived: answer it now with the reply the seed fixes (inside the callback), or keep it for later.
  static void OnRequest(void* ctx, const tpp_link_request* r);
  /// Offers a reply; true when it is done with.
  bool TryReply(const Owing& w);
  /// Offers the replies that had to wait; they are void after a session was lost.
  void Retry();
  /// Starts an item; the link's result. A start line is printed once the link took it (the ledger's Begin).
  std::int32_t Send(const tpp_soak::Item& it);
  /// Sleeps until a datagram, the next timer or a line on stdin; true when told to quit (or stdin ended).
  bool Sleep();

  /// The arguments.
  UdpArgs a_;
  /// The link.
  PeerLink link_;
  /// The traffic of this role.
  Feed feed_;
  /// The start of this process.
  std::chrono::steady_clock::time_point t0_;
  /// The socket.
  tpp_host_udp udp_ = {};
  /// The bad link.
  tpp_host_bad bad_ = {};
  /// Slots of the bad link.
  std::vector<tpp_host_bad_slot> slots_;
  /// Bytes of the bad link, the transmit buffer and the receive buffer.
  std::vector<std::uint8_t> data_, tx_, rx_;
  /// The operations of the socket and of the bad link.
  tpp_link_transport_ops inner_ = {}, ops_ = {};
  /// The pump.
  tpp_host_pump pump_ = {};
  /// Replies waiting for a free channel.
  std::deque<Owing> owed_;
  /// Next counter of each of the six streams of this role.
  std::uint32_t counters_[6] = {};
  /// Sessions lost seen at the last retry.
  std::uint32_t lost_seen_ = 0;
  /// Results still to come.
  std::int64_t pending_ = 0;
  /// The clock of the current round.
  std::uint64_t now_ = 0;
  /// True after the finished line.
  bool finished_ = false;
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_UDP_PEER_H_
