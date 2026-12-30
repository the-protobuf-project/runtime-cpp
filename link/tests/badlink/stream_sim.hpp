// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/badlink/stream_sim.hpp One run of streaming calls over the bad link: a device that serves the three methods and an app that calls them, round after round, on a virtual clock,
 * until each direction has carried the target number of items. Every item is checked where it arrives: it must be the next one of its call, so a repeat, a
 * gap or a swap fails the run on the spot. A call that does not end with Ok must end with a status that the test names (Unavailable, DeadlineExceeded,
 * ResourceExhausted); none may be left open. @ingroup link_tests */
#ifndef TPP_TESTS_BADLINK_STREAM_SIM_HPP_
#define TPP_TESTS_BADLINK_STREAM_SIM_HPP_

#include <cstdio>
#include <optional>
#include <string>

#include "link/tests/badlink/stream_rig.hpp"

namespace badstream {

/// What a run counted.
struct Tally {
  std::uint64_t req_items = 0, rep_items = 0;                      ///< Items that arrived, once and in order: caller to callee, callee to caller.
  std::uint32_t calls = 0, ok = 0, unavailable = 0, deadline = 0;  ///< Calls started, and how they ended: Ok, session lost, deadline or BUSY nine times.
  std::uint32_t lost = 0, opened = 0;                              ///< Sessions lost and opened, both sides together.
  std::uint64_t vtime_ms = 0;                                      ///< Virtual time of the run.
  std::string fail;                                                ///< The first failure, empty when none.
};

/// The device (callee, end 0 of the pair) and the app (caller, end 1), each behind a bad link on what it sends.
template <Limits L> class Sim {
 public:
  /// Builds the pair (units of mtu bytes: 24..128), both ends and the handlers; check ok().
  Sim(const Profile& p, std::uint64_t seed, std::uint32_t mtu) : q_(TPP_HOST_QUEUE_MEM(256, 128)), r_(q_.size()) {
    NonceState() = static_cast<std::uint32_t>(seed * 2654435761u) | 1u;
    tpp_host_pair_config pc = {};
    pc.mtu = mtu;
    pc.flags = TPP_LINK_T_BOUNDARIES;  // a datagram link that corrupts and reorders: boundaries only, so the CRC trailer and the progress ACKs are on
    pc.mem_ab = q_.data(), pc.mem_ab_len = static_cast<std::uint32_t>(q_.size());
    pc.mem_ba = r_.data(), pc.mem_ba_len = static_cast<std::uint32_t>(r_.size());
    tpp_link_transport_ops o0 = {}, o1 = {};
    ok_ =
        tpp_host_pair_init(&pair_, &pc) == TPP_LINK_OK && tpp_host_pair_ops(&pair_, 0, &o0) == TPP_LINK_OK && tpp_host_pair_ops(&pair_, 1, &o1) == TPP_LINK_OK;
    if (!ok_) {
      return;
    }
    dev_.emplace(o0, p, seed * 2), app_.emplace(o1, p, seed * 2 + 1);
    ok_ = dev_->ok() && app_->ok() && Serve();
    const auto ev = [this](const Event& e) { tally.opened += e.code == Ev::Open ? 1 : 0, tally.lost += e.code == Ev::Lost ? 1 : 0; };
    ok_ = ok_ && dev_->link().on_event(ev).ok() && app_->link().on_event(ev).ok();
  }
  /// True when the run was set up.
  bool ok() const {
    return ok_;
  }
  /// Runs rounds (each starts a call of each shape) until both directions carried target items, or a failure, or max_rounds rounds were started. True when none failed.
  bool Run(std::uint64_t target, std::uint32_t max_rounds);
  /// The units the bad links dropped, repeated, reordered, delayed and corrupted, both directions together.
  tpp_host_bad_counters Bad() const;
  /// What the run counted.
  Tally tally;

 private:
  /// The state of a call that the device serves: where the items must be, what it still has to send.
  struct Served {
    bool used = false;                                          ///< In use.
    std::uint32_t call_id = 0, next = 1, wanted = 0, sent = 0;  ///< The call; the next item expected; for count: how many to send and how many were.
    std::optional<StreamReply<Item>> out;                       ///< For count: the right to answer.
  };
  /// A call that the app has open, one for each shape.
  struct Slot {
    bool active = false, done = false, ended = false;  ///< Started, finished, END sent.
    Rpc status = Rpc::Unknown;                         ///< How it finished.
    std::uint32_t n = 0, next = 1, got = 0;            ///< Items to send, the next one, items received.
    std::uint64_t until = 0;                           ///< Virtual time after which an open call is stuck.
    RequestStreamCall<Item> rc;                        ///< The handle of sum and both.
    Call c;                                            ///< The handle of count.
  };
  bool Serve();                                                   ///< Registers the three methods at the device.
  void Fail(const char* what, std::uint32_t a, std::uint32_t b);  ///< Records the first failure.
  Served* Find(std::uint32_t id);                                 ///< The served call with this id, or null.
  Served* Make(std::uint32_t id);                                 ///< A fresh served call (the entry of that id, a free one, or the next in turn).
  void Settle(Slot& s, std::uint32_t shape, Rpc r);               ///< The app is told that a call is over: counts it and checks the status.
  bool StartRound(std::uint32_t round, std::uint64_t now);        ///< Starts one call of each shape; false when a call did not start.
  void Tick(std::uint64_t now);                                   ///< The application's turn: send, serve, check.
  bool ok_ = false;                                               ///< Set up.
  std::vector<std::uint8_t> q_, r_;                               ///< The memory of the pair.
  tpp_host_pair pair_ = {};                                       ///< The pair.
  std::optional<End<L>> dev_, app_;                               ///< The two ends.
  Served sv_[8];                                                  ///< The served calls.
  std::uint32_t turn_ = 0;                                        ///< The next entry of sv_ to take over.
  Slot slot_[3];                                                  ///< Sum, count and both.
};

}  // namespace badstream

#include "link/tests/badlink/stream_sim_device.hpp"
#include "link/tests/badlink/stream_sim_impl.hpp"

#endif  // TPP_TESTS_BADLINK_STREAM_SIM_HPP_
