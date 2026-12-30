// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_link.h
 * The link under test and its scripted peer, for the reassembly fuzz target. The link is
 * built from the public API only (tpp/link.h), in a block with guard bytes on both sides;
 * the peer's packets are wrapped for the binding (CRC trailer, COBS frame) and the link's
 * units are unwrapped and read back. Every unit the link sends and every call into it is
 * checked.
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_REASSEMBLY_LINK_H_
#define TPP_FUZZ_REASSEMBLY_LINK_H_

#include <cstdint>
#include <vector>

#include "link/fuzz/reassembly/reassembly_model.h"
#include "link/fuzz/reassembly/reassembly_wire.h"
#include "tpp/link.h"

namespace tpp_fuzz {

/** The bindings of the target: the transport facts, and so the framing. */
enum class Binding {
  kPlainReliable,
  kPlainLossy,
  kCrc,
  kStream
};

/** What the first bytes of an input choose. */
struct Params {
  /// BLE like; BLE without RELIABLE; datagrams with the CRC trailer; stream (COBS and
  /// CRC)
  Binding binding = Binding::kPlainReliable;
  /// 20, 64 or 244 (24 at least with the CRC trailer)
  std::uint32_t mtu = 20;
  /// own frag_window and reassembly timeout (0 = default)
  std::uint32_t own_window = 4, reassembly_ms = 0;
  /// the peer's HELLO: frag_window and max_message
  std::uint32_t peer_window = 4, peer_message = 256;
  /// the peer's RELIABLE bit; the state block starts as 0xCD bytes, not zero
  bool peer_reliable = true, dirty = false;
  /// selects the results of the handlers
  std::uint32_t handler = 0;
  std::uint64_t start = 1000; /**< the clock at the start */
};

/** What one drain of poll_send found. */
struct DrainInfo {
  unsigned units = 0, hellos = 0, acks = 0, data = 0; /**< units by type */
};

/** The link, its memory, the clock, the peer's nonce and the checks. */
class Harness {
 public:
  /** Builds and starts the link; ok() tells whether init worked. */
  explicit Harness(const Params& params);
  /** Frees the memory (the link must have been finished with Finish). */
  ~Harness() = default;
  /** Not copyable. */
  Harness(const Harness&) = delete;
  /** Not assignable. */
  Harness& operator=(const Harness&) = delete;

  /** True when the link was initialised. */
  bool ok() const {
    return link_ != nullptr;
  }
  /** The session state. */
  unsigned State() const {
    return tpp_link_get_state(link_);
  }
  /** Gives the link one packet of the peer, wrapped for the binding, with the model told
   * what it is; then drains. one_packet checks the reply rule. */
  DrainInfo Send(const Bytes& packet, unsigned chunk, const Context& context,
                 bool one_packet);
  /** Gives the link wire bytes as they are (a stream in chunks), then drains. */
  DrainInfo SendWire(const Bytes& wire, unsigned chunk);
  /** Moves the clock by dt, ticks, drains. */
  DrainInfo Advance(std::uint64_t dt);
  /** One poll_send call; the unit is read like any other. */
  void PollOne();
  /** A publish of len pattern bytes through the public entry point, checked against the
   * order of section 6.7; then drains. */
  void Publish(unsigned channel, unsigned ack, std::uint32_t id, std::uint32_t len);
  /** Starts the handshake from CLOSED (the link's first nonce). */
  void Up();
  /** The invariants after a step that moved the clock by dt: guards, counters, next
   * deadline. */
  void Check(std::uint64_t dt);
  /** Last check, then deinit. */
  void Finish();
  /** Polls until the link has nothing more to send (bounded). */
  DrainInfo Drain();

  /** The counters as they were at the last check (the two header words first), for the
   * report at exit. */
  const std::uint32_t* Counters() const {
    return counters_;
  }

  /** The model of what the peer sent and what was delivered. */
  Model model;
  /** The parameters. */
  Params params;
  /** The clock in milliseconds. */
  std::uint64_t now = 1000;
  /** The nonce the link last sent in a HELLO (0 until one was seen), and the peer's own.
   */
  std::uint32_t link_nonce = 0, peer_nonce = 0xD4C3B2A1u;
  /** True when a raw packet may have changed what the link knows of the peer's nonce: the
   * CRC of its DATA and ACK is then not checked. */
  bool uncertain = false;
  /** The seq of the last DATA unit of each channel and ACKREQ space that the link sent,
   * or -1. */
  int link_seq[16][2];

 private:
  /** The on_message callback. */
  static std::int32_t OnMessage(void* user, const tpp_link_message* m);
  /** The on_request callback. */
  static std::int32_t OnRequest(void* user, const tpp_link_request* r);
  /** The on_event callback. */
  static void OnEvent(void* user, const tpp_link_event* e);
  /** The on_result callback of a publish. */
  static void OnResult(void* user, const tpp_link_result* r);
  /** A delivery to the application: the model checks it; the result is the handler's,
   * picked by the input. */
  std::int32_t Handle(unsigned channel, std::uint32_t id, unsigned ack,
                      const std::uint8_t* payload, std::uint32_t len);
  /** From inside a callback: calls that are not allowed there must answer BAD_STATE. */
  void Reenter();
  /** The packet as the binding puts it on the wire: CRC trailer, COBS frame. */
  Bytes Wrap(const Bytes& packet);
  /** Gives wire bytes to the link: one unit, or a stream in chunks. */
  void Receive(const Bytes& wire, unsigned chunk);
  /** Reads one unit of the link and records it in info. */
  void Take(const std::uint8_t* unit, std::uint32_t n, DrainInfo* info);
  /** The guard bytes around the state block and behind the poll_send buffer are what they
   * were. */
  void CheckGuards() const;

  /** The configuration of the link. */
  tpp_link_config cfg_ = {};
  /** The state block with 16 guard bytes on each side (and the padding to 8 bytes). */
  std::vector<std::uint64_t> mem_;
  /** The poll_send buffer, wire_unit_size bytes and a guard behind it. */
  std::vector<std::uint8_t> out_;
  /** Bytes of the state block, of the poll_send buffer, and of the largest packet the
   * link may send. */
  std::uint32_t size_ = 0, cap_ = 0, usable_ = 0;
  /** The link. */
  tpp_link* link_ = nullptr;
  /** The counters as they were after the last step (as words, the two header words
   * included). */
  std::uint32_t counters_[38] = {};
  /** The clock at the last unit that was given to the link (for the idle-gap 00 of the
   * stream). */
  std::uint64_t last_send_ = 0;
  /** Deliveries so far (selects the handler result). */
  unsigned calls_ = 0;
  /** True once a unit was given to the link. */
  bool sent_any_ = false;
};

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_REASSEMBLY_LINK_H_
