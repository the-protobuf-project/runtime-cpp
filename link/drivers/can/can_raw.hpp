// Raw nodes of the CAN driver tests: a port on a simulated bus and the engine of the driver with no Link above it, for the rules of spec.md 4.8 that need time or a port. Not shipped.
#ifndef TPP_LINK_DRIVERS_CAN_CAN_RAW_HPP_
#define TPP_LINK_DRIVERS_CAN_CAN_RAW_HPP_

#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "link/drivers/can/engine.h"
#include "link/platforms/stacks/can/sim/sim.h"

namespace can_test {

/// One raw node: the engine of the driver (tpp_can_drv_*) over a port, a unit offered and units taken by hand.
class Raw {
 public:
  /// Joins the port to the driver with the identifiers tx and rx, the frame flags (TPP_CAN_F_*), the unit size, the BS and STmin this node announces and the hand-over H. The buffer has
  /// 16 bytes of canary after the size that the driver asks for (Canary).
  Raw(std::uint32_t tx, std::uint32_t rx, std::uint32_t flags = 0, std::uint32_t unit = 244, std::uint32_t bs = 0, std::uint32_t stmin = 0, std::uint32_t hand = 1)
      : buffer_(TPP_LINK_CAN_BUFFER_H(unit, hand != 0 ? hand : 1U) + 16, 0xA5), size_(TPP_LINK_CAN_BUFFER_H(unit, hand != 0 ? hand : 1U)) {
    opt_.struct_size = sizeof(opt_);
    opt_.abi_version = TPP_LINK_ABI_VERSION;
    opt_.port = &port;
    opt_.state = &st;
    opt_.buffer = buffer_.data();
    opt_.buffer_len = size_;
    opt_.hand_over = hand;
    opt_.tx_id = tx;
    opt_.rx_id = rx;
    opt_.flags = flags;
    opt_.unit = unit;
    opt_.bs = bs;
    opt_.stmin = stmin;
    opt_.txdl = (flags & TPP_CAN_F_FD) != 0 ? 64 : 8;
  }
  /// Not copyable: the options point into the node.
  Raw(const Raw&) = delete;
  /// Not assignable.
  Raw& operator=(const Raw&) = delete;
  /// Starts the driver; call it after the port is attached to a bus. The code of tpp_can_drv_init.
  std::int32_t Start() { return tpp_can_drv_init(&st, &opt_); }
  /// One pass of the driver at the time of the port.
  void Pass() { tpp_can_drv_pass(&st); }
  /// Offers a unit (the code of tpp_can_drv_offer).
  std::int32_t Offer(const std::vector<std::uint8_t>& u) { return tpp_can_drv_offer(&st, u.data(), static_cast<std::uint32_t>(u.size())); }
  /// Takes the oldest complete unit into *u; false when none waits.
  bool Take(std::vector<std::uint8_t>* u) {
    std::vector<std::uint8_t> b(opt_.unit);
    std::uint32_t n = 0;
    if (tpp_can_drv_take(&st, b.data(), static_cast<std::uint32_t>(b.size()), &n) != 0 || n == 0) return false;
    u->assign(b.begin(), b.begin() + n);
    return true;
  }
  /// True while the bytes after the buffer that the driver asked for are untouched.
  bool Canary() const {
    for (std::size_t i = size_; i < buffer_.size(); i++) {
      if (buffer_[i] != 0xA5) return false;
    }
    return true;
  }
  /// True when no unit is on its way.
  bool Idle() const { return tpp_isotp_tx_idle(&st.tx) != 0; }
  /// The counters of the binding.
  const tpp_isotp_counters& ctr() const { return st.ctr; }
  /// The node runs only every period milliseconds (a slow application).
  std::uint32_t period = 1;
  /// The port, and the state of the driver.
  tpp_can port = {};
  /// The state of the driver (caller storage).
  tpp_link_can_state st = {};

 private:
  /// The options and the buffer of the driver.
  tpp_link_can_options opt_ = {};
  /// The buffer of the driver, and the size it asked for.
  std::vector<std::uint8_t> buffer_;
  /// The size of the buffer that the driver asked for.
  std::uint32_t size_;
};

/// A frame that a tap saw: when (ms), and its identifier and data.
struct Seen {
  /// The virtual time, in ms, at which the tap read it.
  std::uint64_t t;
  /// The identifier.
  std::uint32_t id;
  /// The data bytes.
  std::vector<std::uint8_t> data;
};

/// A simulated bus, a clock that moves one millisecond at a time, raw nodes, and a tap that records every frame it hears.
class RawBus {
 public:
  /// A bus at 500 kbit/s.
  RawBus() { tpp_can_sim_init(&bus, 500000); }
  /// Attaches a raw node as node number idx and starts its driver; the code of its Start.
  std::int32_t Add(Raw* n, std::uint32_t idx) {
    nodes_.push_back(n);
    tpp_can_sim_attach(&bus, idx, &n->port);
    return n->Start();
  }
  /// Attaches the tap as node number idx.
  void AddTap(std::uint32_t idx) { tpp_can_sim_attach(&bus, idx, &tap_); }
  /// Runs ms milliseconds: the bus, the tap, then every node's pass, in rounds so that frames can follow each other within a millisecond.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; i++) {
      now++;
      for (int round = 0; round < 6; round++) {
        tpp_can_sim_run(&bus, now);
        for (tpp_can_event e; tpp_can_next(&tap_, &e) == 1;) {
          if (e.kind == TPP_CAN_EV_FRAME) seen.push_back({now, e.frame.id, std::vector<std::uint8_t>(e.frame.data, e.frame.data + e.frame.len)});
        }
        for (Raw* n : nodes_) {
          if (now % n->period == 0) n->Pass();
        }
      }
    }
  }
  /// The bus.
  tpp_can_sim bus;
  /// The time in ms.
  std::uint64_t now = 0;
  /// The frames the tap heard.
  std::vector<Seen> seen;

 private:
  /// The nodes, and the port of the tap.
  std::vector<Raw*> nodes_;
  /// The port of the tap.
  tpp_can tap_ = {};
};

}  // namespace can_test

#endif  // TPP_LINK_DRIVERS_CAN_CAN_RAW_HPP_
