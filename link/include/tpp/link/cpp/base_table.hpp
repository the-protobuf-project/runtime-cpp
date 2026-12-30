// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/base_table.hpp
 * The handler table of LinkBase: find, claim, retire, reserve, and the table of results
 * awaited (api.md section 5.1). A second serve of an id that has a handler is refused
 * (InvalidArgument) and keeps the first; a topic's subscriber is replaced by a later one
 * of the same topic (generator.md 12.12.29).
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_TABLE_HPP_
#define TPP_LINK_CPP_BASE_TABLE_HPP_

#include "tpp/link/cpp/base_core.hpp"

namespace tpp::link {

/** The definition of LinkHandlers::find (documented in base_handlers.hpp). */
inline Entry* LinkHandlers::find(std::uint32_t id) {
  for (std::uint32_t i = 0; i < b_.table_n; ++i) {
    if (b_.table[i].kind != Kind::Free && b_.table[i].id == id) {
      return &b_.table[i];
    }
  }
  return nullptr;
}

/** True when an entry of kind old may become kind next: a reserved one is taken by a
 * handler, a topic by another subscriber, any by retire; nothing else is replaced.
 * @param old the kind of the entry now @param next the kind it would take @return true
 * when an entry of kind old may become kind next */
inline bool may_become(Kind old, Kind next) {
  if (old == Kind::Reserved) {
    return next != Kind::Reserved;
  }
  return next == Kind::Retired || (old == Kind::Topic && next == Kind::Topic);
}

/** The definition of LinkHandlers::claim (documented in base_handlers.hpp). */
inline Status LinkHandlers::claim(std::uint32_t id, Kind kind, Entry*& out) {
  if (id < TPP_LINK_FIRST_ID || id > 16383) {
    return Status::InvalidArgument;
  }
  Entry* e = find(id);
  if (e != nullptr && e->kind == Kind::Retired) {
    return Status::UnknownId;
  }
  if (e != nullptr && !may_become(e->kind, kind)) {
    return Status::InvalidArgument;
  }
  for (std::uint32_t i = 0; e == nullptr && i < b_.table_n; ++i) {
    if (b_.table[i].kind == Kind::Free) {
      e = &b_.table[i];
    }
  }
  if (e == nullptr) {
    return Status::BufferTooSmall;
  }
  e->id = id;
  e->kind = kind;
  if (kind == Kind::Reserved || kind == Kind::Retired) {
    e->fn = nullptr;
  }
  out = e;
  return Status::Ok;
}

/** The definition of LinkHandlers::retire (documented in base_handlers.hpp). */
inline Status LinkHandlers::retire(std::uint32_t id) {
  Entry* e = nullptr;
  const Status s = claim(id, Kind::Retired, e);
  return s.value() == Status::UnknownId ? Status(Status::Ok) : s;
}

/** The definition of LinkHandlers::reserve (documented in base_handlers.hpp): every id is
 * checked and the room counted before anything is written. */
inline Status LinkHandlers::reserve(std::span<const std::uint32_t> ids,
                                    std::span<const std::uint32_t> retired) {
  std::uint32_t need = static_cast<std::uint32_t>(ids.size()), room = 0;
  for (const std::uint32_t id : ids) {
    if (id < TPP_LINK_FIRST_ID || id > 16383) {
      return Status::InvalidArgument;
    }
    if (const Entry* e = find(id); e != nullptr) {
      return e->kind == Kind::Retired ? Status(Status::UnknownId)
                                      : Status(Status::InvalidArgument);
    }
  }
  for (const std::uint32_t id : retired) {
    if (id < TPP_LINK_FIRST_ID || id > 16383) {
      return Status::InvalidArgument;
    }
    if (find(id) == nullptr) {
      ++need;
    }
  }
  for (std::uint32_t i = 0; i < b_.table_n; ++i) {
    room += b_.table[i].kind == Kind::Free ? 1u : 0u;
  }
  if (need > room) {
    return Status::BufferTooSmall;
  }
  Entry* e = nullptr;
  for (const std::uint32_t id : ids) {
    (void)claim(id, Kind::Reserved, e);
  }
  for (const std::uint32_t id : retired) {
    (void)retire(id);
  }
  return Status::Ok;
}

/** The definition of LinkBase::take_pending (documented in base.hpp). */
inline Pending* LinkBase::take_pending() {
  for (std::uint32_t i = 0; i < b_.pend_n; ++i) {
    if (!b_.pend[i].used) {
      b_.pend[i] = Pending{};
      b_.pend[i].used = true;
      b_.pend[i].owner = this;
      return &b_.pend[i];
    }
  }
  return nullptr;
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_TABLE_HPP_
