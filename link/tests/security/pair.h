// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/pair.h
 * Two links of the core joined by a wire that a test can read and change: each side has
 * its own crypto interface (fixed ephemeral keys over the host provider), its key table
 * and its scratch buffer; Pump carries every unit from one side to the other and shows it
 * to a hook first (it may change or drop it). The negative tests of the core use it.
 * @ingroup link_tests */
#ifndef TPP_LINK_TESTS_SECURITY_PAIR_H_
#define TPP_LINK_TESTS_SECURITY_PAIR_H_

#include <array>
#include <cstring>
#include <functional>
#include <map>
#include <vector>

#include "fixed_crypto.h"
#include "tpp/link.h"
#include "tpp/link/security.h"

namespace tpp_sec {

/** A 32-byte key. */
using Key = std::array<uint8_t, 32>;
/** The bytes of one unit on the wire. */
using Unit = std::vector<uint8_t>;

/** The ephemeral private keys of RFC 7748 section 6.1 (Alice and Bob), the fixed ones of
 * the vectors. */
Key alice();
/** The other one: the private key of the responder. */
Key bob();

/** One link with its application: callbacks, events, messages received, and its own
 * crypto. */
class Side {
 public:
  /** An event as the application saw it. */
  struct Event {
    uint32_t code;  ///< TPP_LINK_EV_*.
    int32_t arg;    ///< Its argument.
  };
  /** mtu is the unit size; secure makes it a required side with key 1 = key and key_id 1;
   * off leaves it an off side (no security enabled at all). */
  Side(uint32_t nonce, uint32_t mtu, bool secure, const Key& key);
  /** Deinit wipes the keys. */
  ~Side() {
    tpp_link_deinit(link);
  }
  /** The key that this side holds for id 1; a test may change it before up. */
  Key key;
  /** False makes key_for answer NOT_FOUND for every id: this side has no key at all. */
  bool has_key = true;
  /** The link. */
  tpp_link* link = nullptr;
  /** The crypto interface of this side: queue ephemeral keys, force a failure. */
  FixedCrypto crypto;
  /** Everything the application was told, in order. */
  std::vector<Event> events;
  /** The payload of every message received. */
  std::vector<Unit> messages;
  /** How many events with this code and arg (arg -1: any). */
  int count(uint32_t code, int32_t arg = -1) const;
  /** The counters PLAIN, NO_KEYS, REPLAY and AUTH. */
  tpp_link_security_counters counters() const;
  /** Publishes payload on channel 1, id 32 (best effort when ack is 0); the result of
   * tpp_link_publish. */
  int32_t publish(const Unit& payload, uint32_t ack, uint64_t now);

 private:
  /** The callback on_message: keeps the payload. */
  static int32_t on_message(void* u, const tpp_link_message* m);
  /** The callback on_request: takes the call and never answers. */
  static int32_t on_request(void*, const tpp_link_request*) {
    return TPP_LINK_OK;
  }
  /** The callbacks on_item and on_ritem: take the item. */
  static int32_t on_item(void*, const tpp_link_item*) {
    return TPP_LINK_OK;
  }
  /** The callback on_event: keeps the code and the argument. */
  static void on_event(void* u, const tpp_link_event* e);
  /** The nonce source: counts up from the nonce of the side. */
  static uint32_t next_nonce(void* u) {
    return ++static_cast<Side*>(u)->nonce_;
  }
  /** The key lookup of the security configuration: key 1 only. */
  static int32_t key_for(void* u, uint32_t id, uint8_t k[32]);
  std::vector<uint64_t> block_;    /**< the state block of the link */
  std::vector<uint8_t> scratch_;   /**< the buffer that a SEALED packet is opened into */
  std::vector<uint32_t> digests_;  /**< the name digests of the configuration */
  std::vector<uint8_t> codecs_{1}; /**< the codec ids of the configuration */
  /// the configuration the link was made from (codecs and digests point into this object)
  tpp_link_config cfg_{};
  /// the nonce of the last restart: next_nonce counts up from it
  uint32_t nonce_;
  bool secure_; /**< a required side: security is enabled */
};

/** True when u is a SEALED packet (control byte 30). */
inline bool is_sealed(const Unit& u) {
  return !u.empty() && u[0] == 0x30;
}
/** True when u is a HELLO. */
inline bool is_hello(const Unit& u) {
  return !u.empty() && u[0] != 0x30 && ((u[0] >> 4) & 3) == 0;
}
/** True when u is a plain DATA packet of channel 0 with kind SECURE (kind 3): a handshake
 * message. */
inline bool is_secure(const Unit& u) {
  return u.size() > 1 && ((u[0] >> 4) & 3) == 1 && u[1] == 0x03;
}

/** Two sides, side 0 (A) and side 1 (B), and the wire between them. */
class Pair {
 public:
  /** Both sides are required with the same key, unit 244 (mtu_a and mtu_b change it),
   * nonces such that B is the initiator; changes are made through a and b before up(). */
  explicit Pair(bool a_secure = true, bool b_secure = true, uint32_t mtu_a = 244,
                uint32_t mtu_b = 244);
  /** A and B. */
  Side a, b;
  /** The clock in ms. */
  uint64_t now = 0;
  /** Every unit that was sent: who sent it, and the bytes as sent (before the hook). */
  std::vector<std::pair<int, Unit>> log;
  /** Called for every unit with the sender (0 or 1); it may change the unit; false drops
   * it. */
  std::function<bool(int, Unit&)> hook;
  /** Transport up on both sides (A first), then Pump. */
  void up();
  /** Carries units until none is left (at most 400 rounds); the clock does not move. */
  void pump();
  /** Moves the clock by ms and ticks both sides, then pump. */
  void advance(uint64_t ms);
  /** True when both sides are OPEN. */
  bool open() const;
  /** The number of plain units that side from sent and that a required side may not send
   * plain: DATA other than SECURE, and an ACK of a channel above 0. */
  int leaks(int from) const;
  /** The index-th unit that side from sent (as sent, before the hook); empty when there
   * is none. */
  Unit sent(int from, size_t index) const;
};

}  // namespace tpp_sec

#endif /* TPP_LINK_TESTS_SECURITY_PAIR_H_ */
