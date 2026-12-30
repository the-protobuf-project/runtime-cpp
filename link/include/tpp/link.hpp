// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link.hpp
 * Link v1, the C++20 API (api.md sections 1.2 and 5.1): a header-only layer over the C
 * core. Include this one, and link tpp_link. It adds types and convenience only:
 * Link<Limits>, Topic<T>, Method<Req, Rep>, CodecFor<T>, on, serve, publish, call, reply,
 * cancel (Call), close, ping, retire, pump, a fixed handler table, and the ports of a
 * generated service (ports.hpp). All behaviour stays in C. No exceptions, no RTTI, no
 * heap. Standard headers used: array, chrono, cstddef, cstdint, concepts,
 * initializer_list, new, span, type_traits, utility (span and chrono are the ones that
 * C++20 does not list as freestanding).
 * @ingroup link_cpp */
#ifndef TPP_LINK_HPP_
#define TPP_LINK_HPP_

#include "tpp/link.h"
#include "tpp/link/cpp/base.hpp"
#include "tpp/link/cpp/base_core.hpp"
#include "tpp/link/cpp/base_dispatch.hpp"
#include "tpp/link/cpp/base_entry.hpp"
#include "tpp/link/cpp/base_handlers.hpp"
#include "tpp/link/cpp/base_ready.hpp"
#include "tpp/link/cpp/base_state.hpp"
#include "tpp/link/cpp/base_steps.hpp"
#include "tpp/link/cpp/base_stream.hpp"
#include "tpp/link/cpp/base_table.hpp"
#include "tpp/link/cpp/call.hpp"
#include "tpp/link/cpp/closure.hpp"
#include "tpp/link/cpp/codec.hpp"
#include "tpp/link/cpp/link.hpp"
#include "tpp/link/cpp/methods.hpp"
#include "tpp/link/cpp/ports.hpp"
#include "tpp/link/cpp/pump.hpp"
#include "tpp/link/cpp/sizes.hpp"
#include "tpp/link/cpp/status.hpp"
#include "tpp/link/cpp/stream_call.hpp"
#include "tpp/link/cpp/stream_table.hpp"
#include "tpp/link/cpp/types.hpp"
#include "tpp/link/cpp/typed.hpp"
#include "tpp/link/cpp/typed_stream.hpp"

#endif  // TPP_LINK_HPP_
