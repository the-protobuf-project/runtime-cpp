// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/fake_link.cc fake_link.cc: the tpp_link_* functions
 * that the runner calls, over the state of fake_core.h (fake_core.cc has the rest).
 * @ingroup link_tests */
#include <string>

#include "link/tests/vectors/harness/fake_core.h"

namespace {

// Logs the entry point, runs the test's hook, and returns the configured result.
std::int32_t Enter(const char* name, std::uint64_t now,
                   const linkvec::Bytes& data = linkvec::Bytes(),
                   const std::string& arg = "") {
  linkvec::fake::Core& c = linkvec::fake::Instance();
  c.last_now = now;
  c.log.push_back(std::string(name) + (arg.empty() ? "" : " " + arg) +
                  (data.empty() ? "" : " " + linkvec::ToHex(data)));
  if (c.on_call) {
    c.on_call(name, data);
  }
  const auto it = c.result.find(name);
  return it == c.result.end() ? TPP_LINK_OK : it->second;
}

}  // namespace

using linkvec::fake::Instance;

extern "C" {

/// 64 bytes when the configuration has codecs, 0 (invalid) otherwise.
uint32_t tpp_link_state_size(const tpp_link_config* cfg) {
  return cfg->codecs_len == 0 ? 0u : 64u;
}

/// The unit size is the mtu of the configuration.
uint32_t tpp_link_wire_unit_size(const tpp_link_config* cfg) {
  return cfg->mtu;
}

/// Keeps the configuration, checks the memory block and makes it the link; always OK.
int32_t tpp_link_init(void* memory, uint32_t memory_len, const tpp_link_config* cfg,
                      tpp_link** out) {
  linkvec::fake::Core& c = Instance();
  c.cfg = *cfg;
  c.memory_ok =
      reinterpret_cast<std::uintptr_t>(memory) % TPP_LINK_ALIGN == 0 && memory_len >= 64u;
  c.link = static_cast<tpp_link*>(memory);
  c.live = true;
  *out = c.link;
  return TPP_LINK_OK;
}

/// Marks the core as no longer live.
int32_t tpp_link_deinit(tpp_link*) {
  Instance().live = false;
  return TPP_LINK_OK;
}

/// Keeps the nonce and logs "up".
int32_t tpp_link_transport_up(tpp_link*, uint32_t nonce, uint64_t now) {
  Instance().up_nonce = nonce;
  return Enter("up", now);
}

/// Logs "down".
int32_t tpp_link_transport_down(tpp_link*, uint64_t now) {
  return Enter("down", now);
}
/// Logs "close" with the reason.
int32_t tpp_link_close(tpp_link*, uint32_t reason, uint64_t now) {
  return Enter("close", now, linkvec::Bytes(), std::to_string(reason));
}
/// Logs "set_mtu" with the mtu.
int32_t tpp_link_set_mtu(tpp_link*, uint32_t mtu, uint64_t now) {
  return Enter("set_mtu", now, linkvec::Bytes(), std::to_string(mtu));
}
/// Logs "tick".
int32_t tpp_link_tick(tpp_link*, uint64_t now) {
  return Enter("tick", now);
}
/// Logs "receive" with the bytes received.
int32_t tpp_link_receive(tpp_link*, const uint8_t* data, uint32_t len, uint64_t now) {
  return Enter("receive", now, linkvec::Bytes(data, data + len));
}

/// The configured deadline.
uint64_t tpp_link_next_deadline(const tpp_link*) {
  return Instance().deadline;
}
/// The configured state.
uint32_t tpp_link_get_state(const tpp_link*) {
  return Instance().state;
}

/// Copies the configured counters into out.
int32_t tpp_link_get_counters(const tpp_link*, tpp_link_counters* out) {
  *out = Instance().counters;
  out->struct_size = sizeof(tpp_link_counters);
  return TPP_LINK_OK;
}

/// Logs "poll_send" and hands out the oldest queued unit (or out_len 0), overrunning the
/// buffer or its length when the core is told to.
int32_t tpp_link_poll_send(tpp_link*, uint8_t* out, uint32_t cap, uint32_t* out_len,
                           uint64_t now) {
  linkvec::fake::Core& c = Instance();
  const int32_t rc = Enter("poll_send", now);
  *out_len = 0;
  if (rc != TPP_LINK_OK || c.tx.empty()) {
    return rc;
  }
  const linkvec::Bytes unit = c.tx.front();
  c.tx.pop_front();
  for (std::size_t i = 0; i < unit.size() && i < cap; ++i) {
    out[i] = unit[i];
  }
  *out_len = static_cast<uint32_t>(unit.size());
  if (c.tx_overrun) {
    out[cap] = 0x00;
  }
  if (c.tx_too_long) {
    *out_len = cap + 1;
  }
  return rc;
}

/// Remembers the on_result and logs "publish" with the payload.
int32_t tpp_link_publish(tpp_link*, const tpp_link_publish_args* a, uint64_t now) {
  linkvec::fake::SetResultCallback(a->on_result, a->user);
  return Enter("publish", now, linkvec::Bytes(a->payload, a->payload + a->payload_len));
}

/// Remembers the on_result, gives the configured call id and logs "call" with the
/// payload.
int32_t tpp_link_call(tpp_link*, const tpp_link_call_args* a, uint32_t* call_id,
                      uint64_t now) {
  linkvec::fake::SetResultCallback(a->on_result, a->user);
  *call_id = Instance().next_call_id;
  return Enter("call", now, linkvec::Bytes(a->payload, a->payload + a->payload_len));
}

/// Logs "cancel".
int32_t tpp_link_cancel(tpp_link*, uint32_t, uint64_t now) {
  return Enter("cancel", now);
}

/// Logs "reply" with the payload.
int32_t tpp_link_reply(tpp_link*, uint32_t, int32_t, const uint8_t* payload, uint32_t len,
                       uint64_t now) {
  return Enter("reply", now, linkvec::Bytes(payload, payload + len));
}

/// Logs "item" with the payload.
int32_t tpp_link_send_item(tpp_link*, uint32_t, const uint8_t* payload, uint32_t len,
                           uint64_t now) {
  return Enter("item", now, linkvec::Bytes(payload, payload + len));
}

/// Logs "end".
int32_t tpp_link_end(tpp_link*, uint32_t, uint64_t now) {
  return Enter("end", now);
}

/// Logs "ritem" with the payload.
int32_t tpp_link_send_ritem(tpp_link*, uint32_t, const uint8_t* payload, uint32_t len,
                            uint64_t now) {
  return Enter("ritem", now, linkvec::Bytes(payload, payload + len));
}

/// Logs "consume".
int32_t tpp_link_consume(tpp_link*, uint32_t, uint32_t, uint32_t, uint64_t now) {
  return Enter("consume", now);
}

/// Remembers the on_result and logs "ping".
int32_t tpp_link_ping(tpp_link*, void* user,
                      void (*on_result)(void*, const tpp_link_result*), uint64_t now) {
  linkvec::fake::SetResultCallback(on_result, user);
  return Enter("ping", now);
}

}  // extern "C"
