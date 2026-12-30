// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/storage.hpp
 * Storage<L>: the bytes of a Link<L> and the connection to its transport, which a factory
 * of a driver fills (no heap, constant-initialised, so a static constinit Storage is
 * fine), and StorageBase, its part that does not depend on the limits. conn.hpp includes
 * it; the Connection a factory returns is a handle on it.
 * @ingroup link_conn */
#ifndef TPP_LINK_DRIVERS_CONN_STORAGE_HPP_
#define TPP_LINK_DRIVERS_CONN_STORAGE_HPP_

#include <cstddef>
#include <cstdint>
#include <new>
#include <span>

#include "link/drivers/conn/conn.h"
#include "tpp/link.hpp"

namespace tpp::link {

/** The part of Storage that does not depend on the limits; use Storage<L>. */
class StorageBase {
 public:
  /** True while a link lives in this storage (a Connect or Use succeeded and it was not
   * closed). @return true while a link lives in this storage (a Connect or Use succeeded
   * and it was not closed) */
  bool in_use() const {
    return link_ != nullptr;
  }
  /**
   * Ends the link and closes what Connect opened (never what Use was given); the storage
   * is empty and can be used again. Harmless twice. First the link is asked to close and
   * the CLOSE is offered once to the transport, which takes it or not without waiting.
   */
  void release() {
    if (link_ != nullptr) {
      destroy_(*this);
      link_ = nullptr;
      destroy_ = nullptr;
    }
    tpp_link_conn_close(&conn_);
  }
  /** The C connection: the operations of the transport and the time of the latest pump.
   * The drivers bind the transport here (see Storage::bare). @return the C connection */
  tpp_link_conn& conn() {
    return conn_;
  }
  /** The link of this storage; null when empty. @return the link of this storage */
  LinkBase* link() const {
    return link_;
  }

 protected:
  /** Empty. */
  constexpr StorageBase() = default;
  /** Not copyable. */
  StorageBase(const StorageBase&) = delete;
  /** Not assignable. */
  StorageBase& operator=(const StorageBase&) = delete;
  /** Not virtual: Storage ends the link itself. */
  ~StorageBase() = default;
  /** The last words: closes l (reason 0) and offers the units it then gives, into tx, to
   * the transport once each; the first refusal ends it. @param l the link @param tx the
   * unit buffer */
  void say_goodbye(LinkBase& l, std::span<std::byte> tx) {
    const tpp_link_transport_ops& ops = conn_.ops;
    if (ops.send == nullptr || !l.close(0, conn_.last_ms).ok()) {
      return;
    }
    for (int i = 0; i < 4; ++i) {
      const Result<std::size_t> n = l.poll_send(tx, conn_.last_ms);
      if (!n || n.value() == 0 ||
          ops.send(ops.user, reinterpret_cast<const std::uint8_t*>(tx.data()),
                   static_cast<std::uint32_t>(n.value())) != TPP_LINK_OK) {
        return;
      }
    }
  }

  /** Gives the conn the source of nonces of the link, as tpp_link_conn_begin does in C:
   * what its events step asks for at every UP. @param fn the nonce source */
  void set_nonce(std::uint32_t (*fn)()) {
    nonce_fn_ = fn;
    conn_.nonce = nullptr;
    conn_.nonce_user = nullptr;
    if (fn == nullptr) {
      return;
    }
    conn_.nonce = [](void* self) { return static_cast<StorageBase*>(self)->nonce_fn_(); };
    conn_.nonce_user = this;
  }

  /// The transport; its link is null, Storage owns the link.
  tpp_link_conn conn_{};
  LinkBase* link_ = nullptr;                 ///< The link built in the storage, or null.
  void (*destroy_)(StorageBase&) = nullptr;  ///< Ends the link; set with link_.
  /// The nonce source of the link, behind conn_.nonce.
  std::uint32_t (*nonce_fn_)() = nullptr;
};

/** Raw aligned bytes for a Link<L> and the connection to its transport; give it to a
 * factory. Constant-initialised: it may be a constinit static. */
template <Limits L> class Storage final : public StorageBase {
 public:
  /** Empty. */
  constexpr Storage() = default;
  /** Ends the link and closes the transport if the factory that filled this storage was a
   * Connect; a Use leaves it open. */
  ~Storage() {
    release();
  }
  /** Builds the link in the bytes, for the factories: null (and nothing built) when the
   * configuration is refused, with the reason in why. @param config the configuration
   * @param facts the facts of the transport @param why receives the reason of a refusal
   * @return the link, or null when the configuration is refused */
  Link<L>* build(const Config& config, const Facts& facts, Status& why) {
    auto* made = ::new (static_cast<void*>(bytes_)) Link<L>(config, facts);
    if (!made->ok()) {
      why = made->status();
      made->~Link();
      return nullptr;
    }
    link_ = made;
    set_nonce(config.nonce);
    destroy_ = [](StorageBase& b) {
      Storage& s = static_cast<Storage&>(b);
      Link<L>* l = std::launder(reinterpret_cast<Link<L>*>(s.bytes_));
      s.say_goodbye(*l, std::span<std::byte>(s.tx_));
      l->~Link();
    };
    return made;
  }
  /** The empty C connection for a driver's attach function, with the line buffer (one
   * more wire unit, for serial) given to it. @return the empty C connection for a
   * driver's attach function, with the line buffer (one more wire unit, for serial) given
   * to it */
  tpp_link_conn& bare() {
    conn_.line = reinterpret_cast<std::uint8_t*>(line_);
    conn_.line_cap = static_cast<std::uint32_t>(sizeof line_);
    return conn_;
  }

 private:
  /// The Link<L>, built by build.
  alignas(TPP_LINK_ALIGN) std::byte bytes_[sizeof(Link<L>)]{};
  /// The line buffer of serial.
  alignas(TPP_LINK_ALIGN) std::byte line_[tx_bytes(L)]{};
  /// The unit buffer of the last words.
  alignas(TPP_LINK_ALIGN) std::byte tx_[tx_bytes(L)]{};
};

}  // namespace tpp::link

#endif  // TPP_LINK_DRIVERS_CONN_STORAGE_HPP_
