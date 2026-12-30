# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The source and header lists of the Link C core groups that have grown past what BUILD.bazel can hold (200 lines)."""

_CORE = "src/tpp/link/core/"

def _core(names, ext):
    return [_CORE + n + ext for n in names]

# Channels, messages and calls: one group, the modules call each other.
LINK_DATA_SRCS = _core([
    "data/call/calls_in",
    "data/call/calls_in_end",
    "data/call/calls_off",
    "data/call/calls_out",
    "data/call/calls_out_end",
    "data/call/calls_out_rx",
    "data/call/calls_out_tab",
    "data/channel/chan_rx",
    "data/channel/chan_rx_frag",
    "data/channel/chan_rx_slot",
    "data/channel/chan_tx",
    "data/channel/chan_tx_ack",
    "data/channel/chan_tx_build",
    "data/channel/chan_tx_entry",
    "data/channel/chan_tx_msg",
    "data/channel/chan_tx_util",
    "data/message/messages",
    "data/message/messages_rx",
    "data/stream/strm_done",
    "data/stream/strm_flush",
    "data/stream/strm_rx",
    "data/stream/strm_send",
    "data/stream/strm_tab",
    "data/trace_msg",
], ".c")

LINK_DATA_HDRS = _core([
    "data/call/calls_in",
    "data/call/calls_out",
    "data/call/calls_out_int",
    "data/channel/chan_rx",
    "data/channel/chan_rx_int",
    "data/channel/chan_tx",
    "data/channel/chan_tx_int",
    "data/channel/chan_tx_slot",
    "data/message/messages",
    "data/stream/strm",
    "data/stream/strm_int",
    "data/stream/strm_send",
    "data/trace_msg",
], ".h")

# The session: HELLO, SETUP, names, codecs, session lost.
LINK_SESSION_SRCS = _core([
    "session/hello",
    "session/hello_rx",
    "session/hello_tx",
    "session/setup",
    "session/setup_ctl",
    "session/setup_rx",
], ".c")

LINK_SESSION_HDRS = _core([
    "session/hello",
    "session/setup",
    "session/setup_int",
], ".h")

# The receive pipeline, the DATA admission, the report of ended messages, the send scheduler and the timers.
LINK_IO_SRCS = _core([
    "io/receive/receive",
    "io/receive/report",
    "io/receive/rx_admit",
    "io/receive/rx_data",
    "io/receive/rx_sealed",
    "io/receive/rx_stream",
    "io/schedule/sched_stream",
    "io/schedule/scheduler",
    "io/schedule/timers",
    "io/trace_pkt",
], ".c")

LINK_IO_HDRS = _core([
    "io/receive/receive",
    "io/receive/report",
    "io/receive/rx_data",
    "io/schedule/scheduler",
    "io/schedule/timers",
    "io/trace_pkt",
], ".h")

# Events (the callbacks) and call tracing (trace.c is empty without --//link:trace=true).
LINK_EVENTS_SRCS = ["src/tpp/link/core/events/" + n + ".c" for n in ["answer", "events", "trace"]]

LINK_EVENTS_HDRS = ["src/tpp/link/core/events/" + n + ".h" for n in ["events", "trace"]]

# Link's own protection (spec.md sections 3.7 and 10): built with --//link:security=true; every file is empty without it.
LINK_SECURITY_SRCS = ["src/tpp/link/security/" + n + ".c" for n in [
    "handshake",
    "hs_msg",
    "noise",
    "noise_msg",
    "sec_enable",
    "sec_rx",
    "sec_tx",
]]

LINK_SECURITY_HDRS = ["src/tpp/link/security/sec_int.h"]

# The public headers of api.md sections 2, 3 and 7 (the target :headers). Include "tpp/link.h".
LINK_PUBLIC_HDRS = [
    "include/tpp/link.h",
    "include/tpp/link/codes.h",
    "include/tpp/link/functions.h",
    "include/tpp/link/reports.h",
    "include/tpp/link/security.h",
    "include/tpp/link/trace.h",
    "include/tpp/link/trace_ring.h",
    "include/tpp/link/transport.h",
    "include/tpp/link/types.h",
    "include/tpp/link_hub.h",
    "include/tpp/link_transport.h",
]

# The headers of the state: what state.h includes (the security ones are read only when TPP_LINK_SECURITY is 1) and what every module includes.
# A header that a public header (include/) includes is public too: it lives in include/, never in src/ (link/bazel/checks/check_headers.sh keeps it so).
LINK_STATE_HDRS = [
    "include/tpp/link/core/limits.h",
    "include/tpp/link/core/options.h",
    "include/tpp/link/core/state.h",
    "include/tpp/link/core/state_kept.h",
    "include/tpp/link/core/state_size.h",
    "include/tpp/link/security/noise.h",
    "include/tpp/link/security/sec_state.h",
    "src/tpp/link/core/api.h",
    "src/tpp/link/core/layout.h",
    "src/tpp/link/core/mem.h",
    "src/tpp/link/security/noise_int.h",
    "src/tpp/link/security/sec.h",
]

# The header-only C++20 layer: tpp/link.hpp and the headers it includes (all in include/).
LINK_CPP_HDRS = ["include/tpp/" + h for h in [
    "link.hpp",
    "link/cpp/base.hpp",
    "link/cpp/buffers.hpp",
    "link/cpp/base_core.hpp",
    "link/cpp/base_dispatch.hpp",
    "link/cpp/base_entry.hpp",
    "link/cpp/base_handlers.hpp",
    "link/cpp/base_ready.hpp",
    "link/cpp/base_state.hpp",
    "link/cpp/base_steps.hpp",
    "link/cpp/base_stream.hpp",
    "link/cpp/base_table.hpp",
    "link/cpp/call.hpp",
    "link/cpp/closure.hpp",
    "link/cpp/codec.hpp",
    "link/cpp/forward.hpp",
    "link/cpp/limits.hpp",
    "link/cpp/link.hpp",
    "link/cpp/methods.hpp",
    "link/cpp/parked.hpp",
    "link/cpp/ports.hpp",
    "link/cpp/ports_stream.hpp",
    "link/cpp/ports_topic.hpp",
    "link/cpp/ports_unary.hpp",
    "link/cpp/pump.hpp",
    "link/cpp/security.hpp",
    "link/cpp/service.hpp",
    "link/cpp/sizes.hpp",
    "link/cpp/status.hpp",
    "link/cpp/stream_call.hpp",
    "link/cpp/stream_table.hpp",
    "link/cpp/trace.hpp",
    "link/cpp/typed.hpp",
    "link/cpp/typed_stream.hpp",
    "link/cpp/types.hpp",
]]
