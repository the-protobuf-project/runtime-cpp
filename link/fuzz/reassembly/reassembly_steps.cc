// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_steps.cc The other steps of the scripted peer:
 * ACKs, raw bytes, the clock, poll, publish, HELLO (see reassembly_script.h).
 * @ingroup link_fuzz */
#include "link/fuzz/reassembly/reassembly_script.h"

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

constexpr std::uint64_t kClock[16] = {0,   1,    10,   50,   99,   100,  101,  400,
                                      401, 1000, 2000, 2999, 3000, 3001, 5000, 20000};
constexpr u32 kSizes[16] = {0,  1,   2,   5,   13,  14,  16,  17,
                            40, 100, 128, 255, 256, 257, 300, 1000};
constexpr u32 kIds[8] = {32, 33, 34, 32, 35, 0, 31, 16383};

}  // namespace

/** An ACK of the link's last acknowledged message of a channel: final with a status, or
 * progress with an offset, or a stray one. */
void Script::Ack(Reader& r) {
  const unsigned sel = r.U8(), mode = r.U8() & 3u, val = r.U8();
  const unsigned ch = (sel & 0x80u) != 0 ? (sel >> 4) & 15u : sel & 3u;
  const int sent = h_->link_seq[ch][1];
  const unsigned seq = mode == 3 || sent < 0 ? val : static_cast<unsigned>(sent);
  const u32 offset = (val & 3u) == 0 ? val * 16u : val;
  const Bytes packet = BuildAck(ch, mode == 1 ? val & 15u : 0u, seq, mode == 2, offset,
                                (val >> 6) != 3 ? 0 : 1);
  h_->Send(packet, 0, Context(), true);
}

/// Sends a HELLO of mode: a handshake, a restart, an invalid one or a repeat.
void Script::Hello(unsigned mode) {
  const Params& p = h_->params;
  if (mode == 0 && h_->State() != TPP_LINK_STATE_OPEN) {
    Handshake();
  } else if (mode == 1) {  // the peer restarts: a new nonce that echoes the link's
    h_->peer_nonce += 0x01010101u;
    Feed(BuildHello(false, h_->peer_nonce, h_->link_nonce, p.peer_message, p.peer_window,
                    p.peer_reliable));
  } else if (mode == 3) {  // not valid: nonce 0
    Feed(BuildHello(true, 0, h_->link_nonce, p.peer_message, p.peer_window,
                    p.peer_reliable));
  } else {
    Feed(BuildHello(true, h_->peer_nonce, h_->link_nonce, p.peer_message, p.peer_window,
                    p.peer_reliable));
  }
}

/** Bytes as they come: a packet that the target wraps for the binding, or the wire bytes
 * themselves. */
void Script::Raw(Reader& r, bool wrapped) {
  const Bytes bytes = r.Take(r.U8());
  const unsigned chunk = r.U8();
  const bool plain = h_->params.binding == Binding::kPlainReliable ||
                     h_->params.binding == Binding::kPlainLossy;
  const bool hello = !bytes.empty() &&
                     (bytes[0] & 0xF0u) == 0;  // may be a HELLO with a nonce of its own
  if (hello || (!wrapped && !plain)) {
    h_->uncertain = true;
  }
  if (wrapped) {
    h_->Send(bytes, chunk, Context(), false);
  } else {
    h_->SendWire(bytes, chunk);
  }
}

/// Plays one step of the input; the time it moved the clock.
std::uint64_t Script::Step(Reader& r) {
  const unsigned op = r.U8();
  if ((op & 0x80u) != 0 && h_->State() != TPP_LINK_STATE_OPEN) {
    Handshake();
  }
  std::uint64_t dt = 0;
  switch (op & 15u) {
    case 4:
      Ack(r);
      break;
    case 5:
      Raw(r, true);
      break;
    case 6:
      Raw(r, false);
      break;
    case 7:
    case 8:
      dt = kClock[r.U8() & 15u];
      h_->Advance(dt);
      break;
    case 9:
      h_->PollOne();
      break;
    case 10:
    case 11: {
      const unsigned sel = r.U8(), size = r.U8(), id = r.U8();
      h_->Publish(sel & 7u, (sel >> 3) & 1u, kIds[id & 7u], kSizes[size & 15u]);
      break;
    }
    case 12:
      Hello(r.U8() & 3u);
      break;
    case 13:
      break;
    default:
      Data(r);
      break;
  }
  return dt;
}

}  // namespace tpp_fuzz
