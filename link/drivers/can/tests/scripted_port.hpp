// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/scripted_port.hpp A CAN port that a test drives by hand
 * (the functions of can.h, defined here, so a test that includes this file links no
 * simulated bus): Write answers as the test says, the events are the ones the test puts
 * in, and every offered frame is kept. Include it in one file of a test binary only. Not
 * shipped. @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_SCRIPTED_PORT_HPP_
#define TPP_LINK_DRIVERS_CAN_SCRIPTED_PORT_HPP_

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <vector>

#include "link/drivers/can/tests/can_raw.hpp"
#include "link/platforms/stacks/can/can.h"
#include "tpp/link/codes.h"

namespace can_test {

/// The state of a scripted port: the answer to each write, the frames offered, and the
/// events to come.
struct Scripted {
  /// The answer to a write of a frame: a TPP_LINK_* code; empty is OK.
  std::function<std::int32_t(const tpp_can_frame&)> answer;
  /// The frames offered, in order, and the tag of each.
  std::vector<tpp_can_frame> offered;
  /// The tags of the offered frames.
  std::vector<std::uint32_t> tags;
  /// The events that tpp_can_next gives, oldest first.
  std::deque<tpp_can_event> evs;
  /// The time of the port in ms, and how often the driver asked it to abort its queue.
  std::uint64_t now = 0;
  /// The number of aborts, and of the calls of the port's wait.
  int aborts = 0, waits = 0;
  /// Tells the driver that the last accepted frame is on the bus.
  void Confirm() {
    tpp_can_event e = {};
    e.kind = TPP_CAN_EV_SENT;
    e.tag = tags.back();
    e.ok = 1;
    evs.push_back(e);
  }
  /// Gives the driver a frame of the peer (the identifier 0x101, classic).
  void Receive(std::initializer_list<std::uint8_t> bytes) {
    tpp_can_event e = {};
    e.kind = TPP_CAN_EV_FRAME;
    e.frame.id = 0x101;
    e.frame.len = static_cast<std::uint8_t>(bytes.size());
    std::copy(bytes.begin(), bytes.end(), e.frame.data);
    evs.push_back(e);
  }
  /// Gives the driver a change of state.
  void State(std::uint8_t state) {
    tpp_can_event e = {};
    e.kind = TPP_CAN_EV_STATE;
    e.state = state;
    evs.push_back(e);
  }
  /// Joins the port p to this script.
  void Attach(tpp_can* p) {
    Scripted* self = this;
    std::memset(p, 0, sizeof *p);
    std::memcpy(p->bytes, &self, sizeof self);
  }
};

/// A driver over a scripted port with the identifiers 0x100 (sent) and 0x101 (received),
/// run at the times the test gives.
struct ScriptedNode {
  /// Starts the driver over a port that answers each write with answer (empty: OK).
  explicit ScriptedNode(
      std::function<std::int32_t(const tpp_can_frame&)> answer = nullptr) {
    script.answer = std::move(answer);
    script.Attach(&node.port);
    EXPECT_EQ(node.Start(), 0);
  }
  /// One pass at the time t (ms).
  void At(std::uint64_t t) {
    script.now = t;
    node.Pass();
  }
  /// Runs the driver at each ms from the time from up to and including to.
  void Every(std::uint64_t from, std::uint64_t to) {
    for (std::uint64_t t = from; t <= to; t++) {
      At(t);
    }
  }
  /// The time the driver next needs a pass.
  std::uint64_t Due() const {
    return tpp_can_drv_due(&node.st);
  }
  /// The bytes of the n-th frame offered.
  std::vector<std::uint8_t> Offered(std::size_t n) const {
    return std::vector<std::uint8_t>(script.offered[n].data,
                                     script.offered[n].data + script.offered[n].len);
  }
  /// The port, and the driver.
  Scripted script;
  /// The driver, with the identifiers 0x100 and 0x101.
  Raw node{0x100, 0x101};
};

/// The script of a port.
inline Scripted* Of(const tpp_can* c) {
  Scripted* s;
  std::memcpy(&s, c->bytes, sizeof s);
  return s;
}

}  // namespace can_test

extern "C" {
/** Not used by a test. */
int32_t tpp_can_open(tpp_can*, const char*) {
  return TPP_LINK_E_UNSUPPORTED;
}
/** Not used by a test. */
int32_t tpp_can_adopt(tpp_can*, int) {
  return TPP_LINK_E_UNSUPPORTED;
}
/** Every frame passes. */
int32_t tpp_can_filters(tpp_can*, const tpp_can_filter*, uint32_t) {
  return TPP_LINK_OK;
}
/** Keeps the frame and gives the answer of the test. */
int32_t tpp_can_write(tpp_can* c, const tpp_can_frame* f, uint32_t tag) {
  can_test::Scripted* s = can_test::Of(c);
  s->offered.push_back(*f);
  s->tags.push_back(tag);
  return s->answer ? s->answer(*f) : TPP_LINK_OK;
}
/** The next event the test put in. */
int32_t tpp_can_next(tpp_can* c, tpp_can_event* e) {
  can_test::Scripted* s = can_test::Of(c);
  if (s->evs.empty()) {
    return 0;
  }
  *e = s->evs.front();
  s->evs.pop_front();
  return 1;
}
/** Counts the call. */
int32_t tpp_can_abort(tpp_can* c) {
  return can_test::Of(c)->aborts++, 0;
}
/** Not used by a test. */
int32_t tpp_can_recover(tpp_can*) {
  return TPP_LINK_OK;
}
/** Virtual time: the test moves it; the calls are counted. */
int32_t tpp_can_wait(tpp_can* c, uint64_t) {
  return can_test::Of(c)->waits++, TPP_LINK_OK;
}
/** FD frames and frames in order. */
uint32_t tpp_can_caps(const tpp_can*) {
  return TPP_CAN_CAP_FD | TPP_CAN_CAP_FIFO;
}
/** The time that the test set. */
uint64_t tpp_can_now_ms(const tpp_can* c) {
  return can_test::Of(c)->now;
}
/** Nothing to close. */
void tpp_can_close(tpp_can*) {}
}

#endif  // TPP_LINK_DRIVERS_CAN_SCRIPTED_PORT_HPP_
