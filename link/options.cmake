# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The build options of the Link member, read by link/CMakeLists.txt (Bazel has the same options in options.bzl): what the core keeps (counters, calls, the
# stream binding, streaming calls), Link's own protection, call tracing, the board and the folder of the vectors, and the 0 or 1 that each option passes on.

# With -DTPP_LINK_COUNTERS=OFF the vector tests (vec_<file>, tests/vectors) are not registered: the vectors check the counters, so they could not pass
# (Bazel skips them the same way with --//link:counters=false); the harness self-tests and link_vectors_test stay.
option(TPP_LINK_COUNTERS "Keep the event counters in the link state (spec.md section 13)" ON)
# With -DTPP_LINK_CALLS=OFF the code of calls (REQUEST, REPLY, CANCEL) is left out: see TPP_LINK_CALLS in core/options.h. The tests that need calls are not registered.
option(TPP_LINK_CALLS "Keep calls (REQUEST, REPLY, CANCEL)" ON)
# With -DTPP_LINK_STREAM=OFF the stream binding (COBS frame, frame splitter) is left out (core/options.h); the tests that need it are not registered.
option(TPP_LINK_STREAM "Keep the stream binding (COBS frame)" ON)
# With -DTPP_LINK_STREAMING=OFF streaming calls (ITEM, END, RITEM, GRANT, RGRANT) are left out: see core/options.h. It needs calls (OFF with CALLS=OFF).
option(TPP_LINK_STREAMING "Keep streaming calls (ITEM, END, RITEM, GRANT, RGRANT; needs calls)" ON)
if(NOT TPP_LINK_CALLS)
  set(TPP_LINK_STREAMING OFF)
endif()
option(TPP_LINK_SECURITY "Add Link's own protection (spec.md 3.7, 10; docs/security.md): Noise handshake, SEALED packets, replay window. Independent review needed." OFF)
option(TPP_LINK_TRACE "Call tracing (docs/tracing.md): the core calls config.on_trace at each moment of a call, publish or stream message; off, no site is compiled (tools/check_trace_off.sh)" OFF)
# The board of the build (api.md section 7.1): boards/<board>/board.cmake in link/platforms names the OS port and the sources. host (default) is a computer and
# builds the posix OS port, the host board and the drivers udp, serial and memory. With any other value only what needs no OS is built: the core, the conn
# layer, the hand-over queue and their tests (no drivers, no tests of the whole link, no benches, no examples, no fuzz targets: they run on a computer).
set(TPP_LINK_BOARD "host" CACHE STRING "The board: host (a computer), or another folder of link/platforms/boards")
set(TPP_LINK_VECTORS_DIR "${TPP_REPO_ROOT}/../link/vectors" CACHE PATH "Directory of the tpp_link *.linkvec test vectors")
set(tpp_src "${CMAKE_CURRENT_SOURCE_DIR}/src/tpp")
if(TPP_LINK_COUNTERS)
  set(tpp_counters_value 1)
else()
  set(tpp_counters_value 0)
endif()
if(TPP_LINK_CALLS)
  set(tpp_calls_value 1)
else()
  set(tpp_calls_value 0)
endif()
if(TPP_LINK_STREAM)
  set(tpp_stream_value 1)
else()
  set(tpp_stream_value 0)
endif()
set(tpp_streaming_value 0)
if(TPP_LINK_STREAMING)
  set(tpp_streaming_value 1)
endif()
