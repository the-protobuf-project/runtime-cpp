"""The source and header lists of the Link C core groups that have grown past what BUILD.bazel can hold (200 lines)."""

_CORE = "src/tpp/link/core/"

def _core(names, ext):
    return [_CORE + n + ext for n in names]

# Channels, messages and calls: one group, the modules call each other.
LINK_DATA_SRCS = _core([
    "calls_in",
    "calls_in_end",
    "calls_off",
    "calls_out",
    "calls_out_end",
    "calls_out_rx",
    "calls_out_tab",
    "chan_rx",
    "chan_rx_frag",
    "chan_rx_slot",
    "chan_tx",
    "chan_tx_ack",
    "chan_tx_build",
    "chan_tx_entry",
    "chan_tx_msg",
    "chan_tx_util",
    "messages",
    "messages_rx",
    "strm_done",
    "strm_flush",
    "strm_rx",
    "strm_send",
    "strm_tab",
    "trace_msg",
], ".c")

LINK_DATA_HDRS = _core([
    "calls_in",
    "calls_out",
    "calls_out_int",
    "chan_rx",
    "chan_rx_int",
    "chan_tx",
    "chan_tx_int",
    "messages",
    "strm",
    "strm_int",
    "trace_msg",
], ".h")

# The session: HELLO, SETUP, names, codecs, session lost.
LINK_SESSION_SRCS = _core([
    "hello",
    "hello_rx",
    "hello_tx",
    "setup",
    "setup_ctl",
    "setup_rx",
], ".c")

LINK_SESSION_HDRS = _core([
    "hello",
    "setup",
    "setup_int",
], ".h")

# The receive pipeline, the DATA admission, the report of ended messages, the send scheduler and the timers.
LINK_IO_SRCS = _core([
    "receive",
    "report",
    "rx_admit",
    "rx_data",
    "rx_sealed",
    "rx_stream",
    "sched_stream",
    "scheduler",
    "timers",
    "trace_pkt",
], ".c")

LINK_IO_HDRS = _core([
    "receive",
    "report",
    "rx_data",
    "scheduler",
    "timers",
    "trace_pkt",
], ".h")

# Events (the callbacks) and call tracing (trace.c is empty without --//link:trace=true).
LINK_EVENTS_SRCS = ["src/tpp/link/core/" + n + ".c" for n in ["events", "trace"]]

LINK_EVENTS_HDRS = ["src/tpp/link/core/" + n + ".h" for n in ["events", "trace"]]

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

# The headers of the state: what state.h includes (the security ones are read only when TPP_LINK_SECURITY is 1) and what every module includes.
# A header that a public header (include/) includes is public too: it lives in include/, never in src/ (tools/check_headers.sh keeps it so).
LINK_STATE_HDRS = [
    "include/tpp/link/core/limits.h",
    "include/tpp/link/core/options.h",
    "include/tpp/link/core/state.h",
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
    "link/cpp/base_core.hpp",
    "link/cpp/base_dispatch.hpp",
    "link/cpp/base_ready.hpp",
    "link/cpp/base_stream.hpp",
    "link/cpp/base_table.hpp",
    "link/cpp/call.hpp",
    "link/cpp/closure.hpp",
    "link/cpp/codec.hpp",
    "link/cpp/forward.hpp",
    "link/cpp/limits.hpp",
    "link/cpp/link.hpp",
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
