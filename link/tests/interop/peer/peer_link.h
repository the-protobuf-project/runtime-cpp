// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/peer_link.h One link of a peer and the lines its
 * callbacks produce, over the public C API only (tpp/link.h); see docs/interop.md
 * section 3. @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_PEER_LINK_H_
#define TPP_HOST_INTEROP_PEER_LINK_H_

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "link/tests/interop/peer/sec/peer_sec.h"
#include "tpp/link.h"

namespace tpp_interop {

/// What an init command carries.
struct LinkSetup {
  /// 0 = A, 1 = B.
  std::uint32_t role = 0;
  /// Unit size (CRC trailer included), transport facts (TPP_LINK_T_*), channels,
  /// max_message, rx slots, tx slots, max_calls, id count.
  std::uint32_t unit = 0, flags = 0, channels = 0, max_message = 0, rx_slots = 0,
                tx_slots = 0, max_calls = 0, ids = 0;
  /// Seed of the nonces.
  std::uint64_t seed = 0;
  /// The stream window of docs/interop.md section 8.1 (0: no streaming).
  std::uint32_t stream_window = 0;
};

/// The setup that the numbers of an init command carry (role, unit, flags, channels,
/// max_message, rx slots, tx slots, max calls, ids, seed, and the optional stream
/// window).
LinkSetup SetupOf(const std::vector<std::uint64_t>& n);

/// A deliberate fault, to prove that the orchestrator notices: report the third delivery
/// twice, or never report the first done line.
enum class Fault : std::uint8_t {
  kNone,
  kDupDelivery,
  kDropDone
};

/// Where the lines of the peer go (one line, no LF).
using EmitFn = void (*)(void* ctx, const std::string& line);

/// A link and its callbacks. Handlers accept every message and request with OK and report
/// them as lines.
class PeerLink {
 public:
  /// A peer that writes its event lines with emit(ctx, line).
  PeerLink(EmitFn emit, void* ctx) : emit_(emit), ctx_(ctx) {}
  /// Gives the link memory back.
  ~PeerLink();
  /// Not copyable.
  PeerLink(const PeerLink&) = delete;
  /// Not assignable.
  PeerLink& operator=(const PeerLink&) = delete;
  /// Builds a fresh link in state CLOSED (the nonce count starts again); the C result. A
  /// refused setup changes nothing.
  std::int32_t Init(const LinkSetup& s);
  /// True after a successful Init.
  bool ready() const {
    return link_ != nullptr;
  }
  /// The entry points of the core, one by one; each returns the C result.
  std::int32_t Up(std::uint64_t now);
  /// transport_down.
  std::int32_t Down(std::uint64_t now);
  /// A reboot: transport_down (the results are reported), a new link object, transport_up
  /// with a new nonce.
  std::int32_t Restart(std::uint64_t now);
  /// tpp_link_close with reason 0.
  std::int32_t Close(std::uint64_t now);
  /// tpp_link_set_mtu.
  std::int32_t SetMtu(std::uint64_t now, std::uint32_t mtu);
  /// tpp_link_receive of one unit.
  std::int32_t Receive(const std::vector<std::uint8_t>& unit, std::uint64_t now);
  /// tpp_link_tick.
  std::int32_t Tick(std::uint64_t now);
  /// tpp_link_poll_send: the next unit, or an empty vector.
  std::int32_t Poll(std::uint64_t now, std::vector<std::uint8_t>* unit);
  /// tpp_link_next_deadline (UINT64_MAX: none).
  std::uint64_t Deadline() const;
  /// An acknowledged (result reported as a done line) or best-effort publish.
  std::int32_t Publish(std::uint64_t now, std::uint32_t chan, std::uint32_t id, bool ack,
                       std::uint32_t tag, const std::vector<std::uint8_t>& p);
  /// A call; its result is reported as a result line.
  std::int32_t Call(std::uint64_t now, std::uint32_t chan, std::uint32_t id,
                    std::uint32_t deadline_ms, std::uint32_t tag,
                    const std::vector<std::uint8_t>& p);
  /// Cancels the call that was started with tag (NOT_FOUND when there is none).
  std::int32_t Cancel(std::uint64_t now, std::uint32_t tag);
  /// Answers a served call.
  std::int32_t Reply(std::uint64_t now, std::uint32_t call, std::uint32_t status,
                     const std::vector<std::uint8_t>& p);
  /// A PING; its result is reported as a done line.
  std::int32_t Ping(std::uint64_t now, std::uint32_t tag);
  /// tpp_link_send_item on the call that tag started (NOT_FOUND when there is none).
  std::int32_t Item(std::uint64_t now, std::uint32_t tag,
                    const std::vector<std::uint8_t>& p);
  /// tpp_link_end on the call that tag started.
  std::int32_t End(std::uint64_t now, std::uint32_t tag);
  /// tpp_link_send_ritem on the served call.
  std::int32_t Ritem(std::uint64_t now, std::uint32_t call,
                     const std::vector<std::uint8_t>& p);
  /// tpp_link_consume: side TPP_LINK_SIDE_CALLER names the call by its tag,
  /// TPP_LINK_SIDE_CALLEE by its call id.
  std::int32_t Consume(std::uint64_t now, std::uint32_t side, std::uint32_t ref,
                       std::uint32_t n);
  /// The counters of the current link object.
  std::int32_t Counters(tpp_link_counters* c) const;
  /// The link, for a pump (UDP mode).
  tpp_link* link() {
    return link_;
  }
  /// A way to build the link other than tpp_link_init on this peer's own memory (the CAN
  /// mode makes it with a driver's factory, which owns the memory): make gives the link
  /// for cfg (the C result, and the link in *out); release ends it, as tpp_link_deinit
  /// ends the other. Set before init; a restart builds again.
  struct Factory {
    /// Builds the link of cfg.
    std::function<std::int32_t(const tpp_link_config& cfg, tpp_link** out)> make;
    /// Ends the link that make built.
    std::function<void()> release;
  };
  /// Takes the factory (see Factory); the default is none.
  void SetFactory(Factory f) {
    factory_ = std::move(f);
  }
  /// The fault to inject.
  Fault fault = Fault::kNone;
  /// The protection of every link this peer builds (a restart builds it again); set
  /// before init. Off by default.
  PeerSecurity security;
  /// Called inside on_request when set (UDP mode answers calls from it).
  void (*on_request)(void* ctx, const tpp_link_request* r) = nullptr;
  /// Sessions lost so far (UDP mode drops its waiting replies when this grows).
  std::uint32_t lost = 0;

 private:
  /// What a result needs to find its way: the tag, and for a call its id.
  struct Ref {
    /// The peer.
    PeerLink* self;
    /// The orchestrator's tag.
    std::uint32_t tag;
    /// True for a call (a result line), false for a publish or ping (a done line).
    bool call;
    /// The call id, once the call was accepted.
    std::uint32_t call_id;
  };
  /// Writes the configuration of s into cfg (callbacks and user: this peer).
  void Fill(const LinkSetup& s, tpp_link_config* cfg);
  /// A trial build of s, thrown away at once: the C result that building it would give
  /// (nothing of this peer changes).
  std::int32_t Probe(const LinkSetup& s);
  /// Starts the link of setup_.
  std::int32_t Build();
  /// Writes a line through the fault filter.
  void Out(const std::string& line);
  /// The callbacks (user = the peer).
  static std::int32_t OnMessage(void* u, const tpp_link_message* m);
  /// A request arrived.
  static std::int32_t OnRequest(void* u, const tpp_link_request* r);
  /// An event.
  static void OnEvent(void* u, const tpp_link_event* e);
  /// An ITEM arrived (callee): the line "item CALL HEX"; OK, not consumed.
  static std::int32_t OnItem(void* u, const tpp_link_item* it);
  /// An RITEM arrived (caller): the line "ritem TAG HEX"; OK, not consumed (NO_HANDLER
  /// when no tag names the call).
  static std::int32_t OnRitem(void* u, const tpp_link_item* it);
  /// The call id that tag started, or 0.
  std::uint32_t CallOf(std::uint32_t tag) const;
  /// A fresh non-zero nonce (the formula of docs/interop.md).
  static std::uint32_t Nonce(void* u);
  /// The end of a publish, call or ping.
  static void OnResult(void* u, const tpp_link_result* r);

  /// Where lines go.
  EmitFn emit_;
  /// Its context.
  void* ctx_;
  /// Ends the link, with the factory's release when there is one.
  void Release();
  /// The factory, when the link is not made by tpp_link_init.
  Factory factory_;
  /// The setup, kept for a restart.
  LinkSetup setup_;
  /// The link and its caller memory.
  tpp_link* link_ = nullptr;
  /// Caller memory of the link.
  std::vector<std::uint64_t> mem_;
  /// The configuration and the codec list it points to.
  tpp_link_config cfg_ = {};
  /// The codec list (raw only).
  std::uint8_t codec_ = TPP_LINK_CODEC_RAW;
  /// Buffer of poll_send, and the buffer that SEALED packets are opened into (a protected
  /// link).
  std::vector<std::uint8_t> tx_, sec_scratch_;
  /// The references of results not yet reported, by tag (node addresses stay valid).
  std::map<std::uint32_t, Ref> refs_;
  /// Nonces handed out, deliveries reported and done lines seen (for the faults).
  std::uint32_t nonces_ = 0, deliveries_ = 0, dones_ = 0;
};

/// The line "counters V1 .. V10" (docs/interop.md section 3) for the counters k.
std::string CountersLine(const tpp_link_counters& k);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_PEER_LINK_H_
