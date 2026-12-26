/**
 * @file conn.hpp
 * The C++ side of link/drivers/conn: Storage<L> holds a Link<L> and the connection to its transport (no heap, constant-initialised, so a
 * static constinit Storage is fine), a factory of a driver (udp.hpp, serial.hpp, memory.hpp) builds the link inside it, and the Connection it
 * returns is the same type for every transport: change the transport and you change one line (the model is runtime-go, streams: Connect owns
 * what it opens, Use borrows and never closes). No exceptions, no RTTI.
 */
#ifndef TPP_LINK_DRIVERS_CONN_CONN_HPP_
#define TPP_LINK_DRIVERS_CONN_CONN_HPP_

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
  /** True while a link lives in this storage (a Connect or Use succeeded and it was not closed). */
  bool in_use() const { return link_ != nullptr; }
  /**
   * Ends the link and closes what Connect opened (never what Use was given); the storage is empty and can be used again. Harmless twice. First the
   * link is asked to close and the CLOSE is offered once to the transport, which takes it or not without waiting.
   */
  void release() {
    if (link_ != nullptr) {
      destroy_(*this);
      link_ = nullptr;
      destroy_ = nullptr;
    }
    tpp_link_conn_close(&conn_);
  }
  /** The C connection: the operations of the transport and the time of the latest pump. The drivers bind the transport here (see Storage::bare). */
  tpp_link_conn& conn() { return conn_; }
  /** The link of this storage; null when empty. */
  LinkBase* link() const { return link_; }

 protected:
  /** Empty. */
  constexpr StorageBase() = default;
  /** Not copyable. */
  StorageBase(const StorageBase&) = delete;
  /** Not assignable. */
  StorageBase& operator=(const StorageBase&) = delete;
  /** Not virtual: Storage ends the link itself. */
  ~StorageBase() = default;
  /** The last words: closes l (reason 0) and offers the units it then gives, into tx, to the transport once each; the first refusal ends it. */
  void say_goodbye(LinkBase& l, std::span<std::byte> tx) {
    const tpp_link_transport_ops& ops = conn_.ops;
    if (ops.send == nullptr || !l.close(0, conn_.last_ms).ok()) return;
    for (int i = 0; i < 4; ++i) {
      const Result<std::size_t> n = l.poll_send(tx, conn_.last_ms);
      if (!n || n.value() == 0 || ops.send(ops.user, reinterpret_cast<const std::uint8_t*>(tx.data()), static_cast<std::uint32_t>(n.value())) != TPP_LINK_OK) return;
    }
  }

  tpp_link_conn conn_{};                     ///< The transport; its link is null, Storage owns the link.
  LinkBase* link_ = nullptr;                 ///< The link built in the storage, or null.
  void (*destroy_)(StorageBase&) = nullptr;  ///< Ends the link; set with link_.
};

/** What a transport offers to LinkBase::pump: the operations of a conn. Always connected: the first pump starts the handshake. */
class OpsTransport {
 public:
  /** Over the operations of a conn, which must outlive it. */
  explicit OpsTransport(const tpp_link_transport_ops& ops) : ops_(ops) {}
  /** What the transport promises. */
  Facts facts() const {
    return {.mtu = ops_.mtu, .boundaries = (ops_.flags & TPP_LINK_T_BOUNDARIES) != 0, .integrity = (ops_.flags & TPP_LINK_T_INTEGRITY) != 0,
            .ordered = (ops_.flags & TPP_LINK_T_ORDERED) != 0, .reliable = (ops_.flags & TPP_LINK_T_RELIABLE) != 0};
  }
  /** Sends one unit: Ok or WouldBlock. */
  Status send(std::span<const std::byte> unit) {
    return Status::from_c(ops_.send(ops_.user, reinterpret_cast<const std::uint8_t*>(unit.data()), static_cast<std::uint32_t>(unit.size())));
  }
  /** Receives one unit or chunk; 0 bytes when none waits. */
  Result<std::size_t> receive(std::span<std::byte> buf) {
    std::uint32_t n = 0;
    const std::int32_t rc = ops_.receive(ops_.user, reinterpret_cast<std::uint8_t*>(buf.data()), static_cast<std::uint32_t>(buf.size()), &n);
    if (rc != TPP_LINK_OK) return Status::from_c(rc);
    return std::size_t{n};
  }
  /** Always true while the conn exists. */
  bool connected() const { return true; }

 private:
  const tpp_link_transport_ops& ops_;  ///< The operations.
};

/** Raw aligned bytes for a Link<L> and the connection to its transport; give it to a factory. Constant-initialised: it may be a constinit static. */
template <Limits L>
class Storage final : public StorageBase {
 public:
  /** Empty. */
  constexpr Storage() = default;
  /** Ends the link and closes the transport if the factory that filled this storage was a Connect; a Use leaves it open. */
  ~Storage() { release(); }
  /** Builds the link in the bytes, for the factories: null (and nothing built) when the configuration is refused, with the reason in why. */
  Link<L>* build(const Config& config, const Facts& facts, Status& why) {
    auto* made = ::new (static_cast<void*>(bytes_)) Link<L>(config, facts);
    if (!made->ok()) {
      why = made->status();
      made->~Link();
      return nullptr;
    }
    link_ = made;
    destroy_ = [](StorageBase& b) {
      Storage& s = static_cast<Storage&>(b);
      Link<L>* l = std::launder(reinterpret_cast<Link<L>*>(s.bytes_));
      s.say_goodbye(*l, std::span<std::byte>(s.tx_));
      l->~Link();
    };
    return made;
  }
  /** The empty C connection for a driver's attach function, with the line buffer (one more wire unit, for serial) given to it. */
  tpp_link_conn& bare() {
    conn_.line = reinterpret_cast<std::uint8_t*>(line_);
    conn_.line_cap = static_cast<std::uint32_t>(sizeof line_);
    return conn_;
  }

 private:
  alignas(TPP_LINK_ALIGN) std::byte bytes_[sizeof(Link<L>)]{};  ///< The Link<L>, built by build.
  alignas(TPP_LINK_ALIGN) std::byte line_[tx_bytes(L)]{};       ///< The line buffer of serial.
  alignas(TPP_LINK_ALIGN) std::byte tx_[tx_bytes(L)]{};         ///< The unit buffer of the last words.
};

/** The same type for every transport: a copyable handle on a link built in a Storage. Valid until close() or until the Storage ends. */
class Connection {
 public:
  /** An empty handle. */
  constexpr Connection() = default;
  /** A handle on the link of s, for the factories. */
  explicit constexpr Connection(StorageBase* s) : s_(s) {}
  /** The link: publish, call, serve, on, state. Null once closed; check open() when in doubt. */
  LinkBase* operator->() const { return s_ == nullptr ? nullptr : s_->link(); }
  /** The link, as a reference; only while open(). */
  LinkBase& operator*() const { return *s_->link(); }
  /** True while the link lives. */
  bool open() const { return s_ != nullptr && s_->in_use(); }
  /** Ok while the link lives and was initialised; BadState once closed. */
  Status status() const { return open() ? s_->link()->status() : Status(Status::BadState); }
  /** Moves the bytes between the link and the transport: receive, tick, send. Returns when to come back, in the caller's milliseconds (UINT64_MAX: only an event). */
  std::uint64_t pump(std::uint64_t now) const {
    if (!open()) return UINT64_MAX;
    s_->conn().last_ms = now;
    OpsTransport t(s_->conn().ops);
    return s_->link()->pump(t, now);
  }
  /** Ends the link and closes what Connect opened (never what Use was given). Harmless twice; every copy of the handle is then closed. */
  void close() const {
    if (s_ != nullptr) s_->release();
  }

 private:
  StorageBase* s_ = nullptr;  ///< The storage; null for an empty handle.
};

namespace detail {

/**
 * The part of every factory after its driver bound the transport in storage.conn(): checks the facts (the required ORDERED and RELIABLE bits; Link adds framing and
 * checksum, so those are never required, but without Limits::stream there is no frame buffer for a byte stream) and builds the link. The missing bits go to *missing
 * when it is not null. On any failure the transport is closed again and the storage is empty.
 */
template <Limits L>
Result<Connection> Adopt(Storage<L>& storage, const Config& config, std::uint32_t required, std::uint32_t* missing) {
  const tpp_link_transport_ops& ops = storage.conn().ops;
  if (missing != nullptr) *missing = 0;
  std::uint32_t lacking = required & (TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE) & ~ops.flags;
  if ((ops.flags & TPP_LINK_T_BOUNDARIES) == 0 && !L.stream) lacking |= TPP_LINK_T_BOUNDARIES;  // no frame buffer was reserved
  if (lacking != 0) {
    if (missing != nullptr) *missing = lacking;
    storage.release();
    return Status::Unsupported;
  }
  OpsTransport t(ops);
  Facts facts = t.facts();
  if (facts.mtu > L.mtu) facts.mtu = L.mtu;
  Status why = Status::Ok;
  if (storage.build(config, facts, why) == nullptr) {
    storage.release();
    return why;
  }
  return Connection(&storage);
}

}  // namespace detail

}  // namespace tpp::link

#endif  // TPP_LINK_DRIVERS_CONN_CONN_HPP_
