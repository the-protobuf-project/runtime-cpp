// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/cpp/trace.hpp
 * Call tracing in C++ (docs/tracing-hooks.md section 2): the codes and groups as enums, the event, and the hook as a plain function with a context. Without TPP_LINK_TRACE the
 * Config fields are ignored and the link keeps no state for them.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_TRACE_HPP_
#define TPP_LINK_CPP_TRACE_HPP_

#include <cstdint>

#include "tpp/link.h"
#include "tpp/link/core/options.h"
#include "tpp/link/trace.h"

namespace tpp::link {

/** What happened (tracing-events.md section 1): the codes of TPP_LINK_TR_*, equal in every runtime. */
enum class TraceCode : std::uint32_t {  // NOLINT(performance-enum-size): the width of the C ABI
  SessionOpen = TPP_LINK_TR_SESSION_OPEN,    ///< The session is open; aux = the agreed mtu.
  SessionLost = TPP_LINK_TR_SESSION_LOST,    ///< The session is lost; aux = the cause (Lost).
  Start = TPP_LINK_TR_START,                 ///< A call or message was accepted by the link.
  FirstOut = TPP_LINK_TR_FIRST_OUT,          ///< The first packet of a message was taken for sending.
  Retx = TPP_LINK_TR_RETX,                   ///< A packet is taken again; aux = the number of the retry.
  Acked = TPP_LINK_TR_ACKED,                 ///< The final ACK (or BUSY) of a message came; status = the ACK status.
  In = TPP_LINK_TR_IN,                       ///< A whole message arrived, before its handler.
  HandlerBegin = TPP_LINK_TR_HANDLER_BEGIN,  ///< The handler of a message is about to run.
  HandlerEnd = TPP_LINK_TR_HANDLER_END,      ///< The handler returned; status = its result as an ACK status.
  ReplyQueued = TPP_LINK_TR_REPLY_QUEUED,    ///< The application's reply was accepted by the link.
  Done = TPP_LINK_TR_DONE,                   ///< The call or message is over; status = how.
  PktOut = TPP_LINK_TR_PKT_OUT,              ///< A unit was handed to the transport.
  PktIn = TPP_LINK_TR_PKT_IN,                ///< A unit arrived and parsed.
  PktDrop = TPP_LINK_TR_PKT_DROP,            ///< A unit or packet was dropped; aux = the counter id.
};

/** The groups of events a hook asks for, as bits of Config::trace_mask. */
enum class TraceMask : std::uint32_t {  // NOLINT(performance-enum-size): the width of the C ABI
  None = 0,                                   ///< No event.
  Session = TPP_LINK_TRACE_SESSION,           ///< SessionOpen and SessionLost.
  Calls = TPP_LINK_TRACE_CALLS,               ///< The events of publishes, requests, replies and cancels.
  Items = TPP_LINK_TRACE_ITEMS,               ///< The events of items, ends and grants.
  Packets = TPP_LINK_TRACE_PACKETS,           ///< PktOut, PktIn and PktDrop.
  Default = TPP_LINK_TRACE_DEFAULT,           ///< Session and calls.
  All = TPP_LINK_TRACE_ALL,                   ///< Every group.
};

/** One trace event: the C struct (a field that does not apply to the code is 0); valid only during the call of the hook. */
using TraceEvent = tpp_link_trace;

/** The code of e as the enum. @param e the trace event @return the code of e as the enum */
constexpr TraceCode code_of(const TraceEvent& e) { return static_cast<TraceCode>(e.code); }

/** The hook: a plain function and a context, never a std::function. It runs inside the entry point that caused the event; a call into the link from it answers BadState. */
using TraceFn = void (*)(void* ctx, const TraceEvent& e);

/** The hook and its context as the link keeps them (empty without TPP_LINK_TRACE); the C core gets a pointer to it as its trace_user. */
struct TraceHook {
#if TPP_LINK_TRACE
  TraceFn fn = nullptr;      ///< The hook, or null.
  void* ctx = nullptr;       ///< Its context.
  /** The C callback: runs fn on the event. @param u the TraceFn to run @param e the C trace event */
  static void run(void* u, const tpp_link_trace* e) {
    const TraceHook* h = static_cast<const TraceHook*>(u);
    if (h->fn != nullptr) h->fn(h->ctx, *e);
  }
#endif
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_TRACE_HPP_
