// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/stream_sim_impl.hpp The members of Sim (stream_sim.hpp): the
 * failure, the calls of the app, and the loop (the device handlers are in
 * stream_sim_device.hpp). @ingroup link_tests */
#ifndef TPP_TESTS_BADLINK_STREAM_SIM_IMPL_HPP_
#define TPP_TESTS_BADLINK_STREAM_SIM_IMPL_HPP_

namespace badstream {

/// The virtual time a call may last, ms (the call's deadline), and how much longer than
/// that the test waits before it calls the call stuck.
inline constexpr std::uint32_t kDeadlineMs = 1500000, kStuckMarginMs = 20000;

/// The definition of Sim::Fail (documented in stream_sim.hpp).
template <Limits L>
void Sim<L>::Fail(const char* what, std::uint32_t a, std::uint32_t b) {
  if (!tally.fail.empty()) {
    return;
  }
  char t[160];
  std::snprintf(t, sizeof t, "%s (%u, %u) at %llu ms", what, static_cast<unsigned>(a),
                static_cast<unsigned>(b),
                static_cast<unsigned long long>(tally.vtime_ms));
  tally.fail = t;
}

/// The definition of Sim::Settle (documented in stream_sim.hpp).
template <Limits L> void Sim<L>::Settle(Slot& s, std::uint32_t shape, Rpc r) {
  s.done = true, s.status = r;
  if (r == Rpc::Ok) {
    ++tally.ok;
    const bool whole =
        shape == 0
            ? s.ended
            : s.got == s.n &&
                  (shape == 1 ||
                   s.ended);  // sum: the reply is the count, checked by its handler
    if (!whole) {
      Fail("a call ended Ok before its items were all there", shape, s.got);
    }
  } else if (r == Rpc::Unavailable) {
    ++tally.unavailable;  // the session was lost: accepted, with the items so far exactly
                          // once and in order
  } else if (r == Rpc::DeadlineExceeded || r == Rpc::ResourceExhausted) {
    ++tally.deadline;  // accepted by name: the deadline passed, or the peer stayed BUSY
                       // for nine sends of one message (spec.md section 6.6)
  } else {
    Fail("a call ended with a status that the test does not accept", shape,
         static_cast<std::uint32_t>(r));
  }
}

/// The definition of Sim::StartRound (documented in stream_sim.hpp).
template <Limits L> bool Sim<L>::StartRound(std::uint32_t round, std::uint64_t now) {
  Link<L>& l = app_->link();
  for (std::uint32_t k = 0; k < 3; ++k) {
    Slot& s = slot_[k];
    s = Slot{};
    s.n = 700 + (round * 211 + k * 97) % 600,
    s.until = now + kDeadlineMs + kStuckMarginMs;
    Slot* sp = &s;
    const auto item = [this, sp, k](Incoming<Item>& in) {
      if (in.value->n != (k == 1 ? sp->got + 1 : 2 * (sp->got + 1))) {
        Fail("reply item out of order or repeated", sp->got + 1, in.value->n);
      }
      ++sp->got, ++tally.rep_items;
    };
    const auto done = [this, sp, k](Rpc r) { Settle(*sp, k, r); };
    if (k == 0) {
      auto r = l.call(
          kSum, kDeadlineMs,
          [this, sp](const Outcome<Item>& o) {
            if (o.ok() && o.value.n != sp->n) {
              Fail("sum: the reply is not the number of items sent", sp->n, o.value.n);
            }
            Settle(*sp, 0, o.status);
          },
          now);
      if (!r) {
        return false;
      }
      s.rc = std::move(r.value());
    } else if (k == 1) {
      auto r = l.call(kCount, Item{s.n}, kDeadlineMs, item, done, now);
      if (!r) {
        return false;
      }
      s.c = std::move(r.value());
    } else {
      auto r = l.call(kBoth, kDeadlineMs, item, done, now);
      if (!r) {
        return false;
      }
      s.rc = std::move(r.value());
    }
    s.active = true;
    ++tally.calls;
  }
  return true;
}

/// The definition of Sim::Tick (documented in stream_sim.hpp).
template <Limits L> void Sim<L>::Tick(std::uint64_t now) {
  for (Served& s : sv_) {  // the device: the items of count, as far as the credit goes,
                           // then its reply
    for (; s.used && s.out && s.sent < s.wanted; ++s.sent) {
      const Status st = s.out->send(Item{s.sent + 1});
      if (st.ok()) {
        continue;
      }
      s.used = st == Status::WouldBlock;  // any other answer: the call is over
      break;
    }
    if (s.used && s.out && s.sent == s.wanted) {
      s.used = !s.out->finish().ok() && s.out->finish() == Status::WouldBlock;
    }
  }
  for (std::uint32_t k = 0; k < 3; ++k) {  // the app: the items of sum and both, then END
    Slot& s = slot_[k];
    if (!s.active || s.done) {
      continue;
    }
    for (int i = 0; k != 1 && i < 4 && s.next <= s.n && s.rc.send(Item{s.next}, now).ok();
         ++i) {
      ++s.next;
    }
    if (k != 1 && s.next > s.n && !s.ended) {
      s.ended = s.rc.end(now).ok();
    }
    if (now > s.until) {
      Fail("a call is stuck: no result after its deadline", k, s.got);
    }
  }
}

/// The definition of Sim::Run (documented in stream_sim.hpp).
template <Limits L> bool Sim<L>::Run(std::uint64_t target, std::uint32_t max_rounds) {
  std::uint64_t now = 1000, waiting = 0;
  std::uint32_t rounds = 0;
  for (; tally.fail.empty(); ++now) {
    tally.vtime_ms = now - 1000;
    dev_->Step(now);
    app_->Step(now);
    Tick(now);
    bool idle = true;
    for (Slot& s : slot_) {
      idle = idle && (!s.active || s.done);
    }
    if (!idle) {
      continue;
    }
    if (tally.req_items >= target && tally.rep_items >= target) {
      break;
    }
    if (rounds >= max_rounds) {
      return Fail("rounds used up before the target", rounds, 0), false;
    }
    if (app_->link().state() != State::Open || dev_->link().state() != State::Open) {
      if (++waiting > 600000) {
        Fail("no session for 600 s", rounds, 0);
      }
    } else if (StartRound(rounds, now)) {
      ++rounds, waiting = 0;
    }
  }
  return tally.fail.empty();
}

/// The definition of Sim::Bad (documented in stream_sim.hpp).
template <Limits L> tpp_host_bad_counters Sim<L>::Bad() const {
  tpp_host_bad_counters t = dev_->Bad();
  const tpp_host_bad_counters u = app_->Bad();
  t.dropped += u.dropped, t.repeated += u.repeated, t.reordered += u.reordered,
      t.delayed += u.delayed, t.corrupted += u.corrupted, t.in += u.in, t.out += u.out;
  return t;
}

}  // namespace badstream

#endif  // TPP_TESTS_BADLINK_STREAM_SIM_IMPL_HPP_
