// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/fuzz/reassembly/reassembly_script.cc The scripted peer: the handshake, and the DATA steps (see reassembly_script.h). @ingroup link_fuzz */
#include "link/fuzz/reassembly/reassembly_script.h"

#include <algorithm>

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

constexpr u32 kSizes[16] = {0, 1, 2, 5, 13, 14, 16, 17, 40, 100, 128, 255, 256, 257, 300, 1000};
constexpr u32 kUnits[4] = {20, 24, 64, 244};
constexpr u32 kIds[8] = {32, 33, 34, 32, 35, 0, 31, 16383};
constexpr u32 kBig[8] = {0, 1, 255, 256, 257, 1000, 65534, 65535};

/** The bytes of the message header of the first fragment (none on channel 0). */
u32 HeaderLen(const DataSpec& s) {
  if (s.channel == 0) {
    return 0;
  }
  switch (s.kind) {
    case 0:
      return VarintLen(s.id);
    case 1:
      return VarintLen(s.id) + 2 + VarintLen(s.deadline);
    case 2:
      return 3;
    case 3:
      return 2;
    default:
      return 0;
  }
}

}  // namespace

/// The parameters of the link, from the first bytes of the input.
Params DecodeParams(Reader& r) {
  static const u32 kMtu[4] = {20, 64, 244, 20}, kWindow[4] = {1, 4, 8, 2}, kPeerWindow[4] = {1, 4, 8, 255}, kMessage[4] = {256, 100, 40, 1};
  static const std::uint64_t kStart[4] = {1000, 0xFFFFF000u, 0x1FFFFFF00ull, 0};
  const unsigned b0 = r.U8(), b1 = r.U8(), b2 = r.U8();
  Params p;
  p.binding = static_cast<Binding>(b0 & 3u);
  p.mtu = kMtu[(b0 >> 2) & 3u];
  p.own_window = kWindow[(b0 >> 4) & 3u];
  p.reassembly_ms = (b0 & 0x40u) != 0 ? 500u : 0u;
  p.peer_reliable = (b0 & 0x80u) == 0;
  p.handler = b1 & 15u;
  p.dirty = (b1 & 0x10u) != 0;
  p.peer_window = kPeerWindow[(b1 >> 5) & 3u];
  p.peer_message = kMessage[b2 & 3u];
  p.start = kStart[(b2 >> 2) & 3u];
  return p;
}

/// Sends packet to the link.
void Script::Feed(const Bytes& packet) {
  h_->Send(packet, 0, Context(), false);
}

/// The SETUP that the peer sends after the HELLO.
Bytes Script::Setup() const {
  DataSpec s;
  s.channel = 0;
  s.kind = 0;
  s.ack = 1;
  s.body = {0x01, 0x06, 0x03, 0x00, 0x7F, 0xBE, 0xBB, 0x14, 0x02, 0x04, 0xE5, 0xAF, 0xA9, 0xBC, 0x03, 0x01, 0x01};  // NAMES, SCHEMA, CODECS
  return BuildData(s);
}

/// Opens the session as the peer: HELLO and SETUP; true when it is open.
bool Script::Handshake() {
  const Params& p = h_->params;
  std::fill(&plan_[0][0], &plan_[0][0] + 32, Plan());
  std::fill(&next_seq_[0][0], &next_seq_[0][0] + 32, 0u);
  h_->uncertain = false;
  if (h_->State() == TPP_LINK_STATE_CLOSED) {
    h_->Up();
    h_->Drain();
  }
  for (int tries = 0; tries < 4 && h_->State() == TPP_LINK_STATE_HELLO; ++tries) {
    Feed(BuildHello(false, h_->peer_nonce, h_->link_nonce, p.peer_message, p.peer_window, p.peer_reliable));
  }
  if (h_->State() != TPP_LINK_STATE_ESTABLISHED) {
    return h_->State() == TPP_LINK_STATE_OPEN;
  }
  Feed(BuildHello(true, h_->peer_nonce, h_->link_nonce, p.peer_message, p.peer_window, p.peer_reliable));
  const int setup_seq = h_->link_seq[0][1];
  Feed(BuildAck(0, 0, setup_seq < 0 ? 0u : static_cast<unsigned>(setup_seq), false, 0));
  Feed(Setup());
  return h_->State() == TPP_LINK_STATE_OPEN;
}

/// Sends a HELLO of mode: a handshake, a restart, an invalid one or a repeat.
void Script::Hello(unsigned mode) {
  const Params& p = h_->params;
  if (mode == 0 && h_->State() != TPP_LINK_STATE_OPEN) {
    Handshake();
  } else if (mode == 1) {  // the peer restarts: a new nonce that echoes the link's
    h_->peer_nonce += 0x01010101u;
    Feed(BuildHello(false, h_->peer_nonce, h_->link_nonce, p.peer_message, p.peer_window, p.peer_reliable));
  } else if (mode == 3) {  // not valid: nonce 0
    Feed(BuildHello(true, 0, h_->link_nonce, p.peer_message, p.peer_window, p.peer_reliable));
  } else {
    Feed(BuildHello(true, h_->peer_nonce, h_->link_nonce, p.peer_message, p.peer_window, p.peer_reliable));
  }
}

/// Sends one DATA packet from the input: a new message, the next fragment, a copy or a twisted one.
void Script::Data(Reader& r) {
  const unsigned sel = r.U8(), act = r.U8(), twist = r.U8(), sz = r.U8(), extra = r.U8();
  const unsigned ch = ((sel >> 2) & 3u) == 3u ? (sel >> 4) : (sel & 3u);  // 1 in 4: any of the 16
  const unsigned k = extra & 15u;
  unsigned kind = k < 9 ? 0u : k < 12 ? 1u : k == 12 ? 2u : k == 13 ? 3u : (extra >> 4);
  unsigned ack = (sel >> 6) & 1u;
  if (ch == 0) {
    kind = k < 9 ? 1u : k == 12 ? 2u : k == 13 ? 0u : kind;  // PING, CLOSE, SETUP
  }
  if (ch == 0 || (kind >= 1 && kind <= 3)) {
    ack = kind == 2 && ch == 0 ? 0u : 1u;  // the ACKREQ rules of section 5.4
  }
  Plan& pl = plan_[ch][ack];
  const unsigned a = act & 7u;
  if (a == 1 || a == 2 || !pl.active) {  // a new message: the next seq of the space
    pl = Plan();
    pl.seq = next_seq_[ch][ack]++ & 255u;
    pl.kind = kind;
    pl.total = kSizes[sz & 15u];
    pl.unit = kUnits[(sz >> 4) & 3u];
    pl.id = kIds[((sz >> 6) & 3u) | ((extra >> 5) & 4u)];
    pl.call_id = 1 + (extra >> 4);
  }
  DataSpec s;
  if (a == 3 && pl.has_last) {
    s = pl.last;  // a copy of the last packet
  } else {
    s.channel = ch;
    s.ack = ack;
    s.kind = pl.kind;
    s.seq = pl.seq;
    s.id = pl.id;
    s.call_id = pl.call_id;
    s.total = pl.total;
    const u32 hdr = HeaderLen(s);
    u32 off = a == 4 ? pl.next + 1 + (twist & 15u) : a == 5 ? 0u : pl.next;  // a gap, the first fragment again, or the next one
    if (a >= 6) {                                                            // fields from the input as they come
      off = a == 6 ? kBig[twist & 7u] : sz * 13u;
      s.total = kBig[(twist >> 3) & 7u];
    }
    const bool first = off == 0, whole = a < 6 && first && 3 + hdr + s.total <= pl.unit;
    s.offset = off;
    s.frag = whole ? 0u : 1u;
    if (a >= 6) {
      s.n = sz & 31u;
    } else if (whole) {
      s.n = s.total;
    } else {
      const u32 room = first ? pl.unit - 3 - 1 - VarintLen(s.total) - hdr : pl.unit - 3 - VarintLen(off);
      s.n = std::min(room, s.total > off ? s.total - off : 0u);
    }
    pl.last = s;
    pl.has_last = true;
    if (a <= 2) {
      pl.next = off + s.n;
      pl.active = pl.next < pl.total;
    }
  }
  unsigned cut = 0;
  if ((twist & 0x80u) != 0) {  // one thing broken
    switch ((twist >> 4) & 7u) {
      case 0:
        s.ack ^= 1u;
        break;
      case 1:
        s.seq = (s.seq + (twist & 15u) + 1u) & 255u;
        break;
      case 2:
        s.total = (twist & 15u) == 15u ? 65535u : s.total + (twist & 15u);
        break;
      case 3:
        s.offset += (twist & 15u) + 1u;
        break;
      case 4:
        s.control_extra = (twist & 1u) != 0 ? 0x04u : (twist & 2u) != 0 ? 0x08u : 0x40u;
        break;
      case 5:
        s.varint_mode = 1 + static_cast<int>(twist & 3u) % 3;
        break;
      case 6:
        cut = (twist & 15u) + 1u;
        break;
      default:
        s.header = false;
        break;
    }
  }
  const unsigned from_payload = std::min(cut, s.n);  // payload bytes cut off are not sent: the message is shorter, as far as the model goes
  s.n -= from_payload;
  h_->model.NoteSent(s);
  Bytes packet = BuildData(s);
  packet.resize(packet.size() > cut - from_payload ? packet.size() - (cut - from_payload) : 0u);
  const Context ctx = {true, s.channel, s.ack, s.seq};
  h_->Send(packet, sz, ctx, true);
}

}  // namespace tpp_fuzz
