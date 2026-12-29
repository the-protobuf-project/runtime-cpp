/** @file link/drivers/conn/conn.hpp
 * The C++ side of link/drivers/conn: Storage<L> holds a Link<L> and the connection to its transport (no heap, constant-initialised, so a
 * static constinit Storage is fine), a factory of a driver (udp.hpp, serial.hpp, memory.hpp) builds the link inside it, and the Connection it
 * returns is the same type for every transport: change the transport and you change one line (the model is runtime-go, streams: Connect owns
 * what it opens, Use borrows and never closes). No exceptions, no RTTI. A factory gives the link Config::nonce, or the default source of its driver
 * (the source of the board of the build) when the Config has none (make.hpp); this layer names no host.
 * @ingroup link_conn */
#ifndef TPP_LINK_DRIVERS_CONN_CONN_HPP_
#define TPP_LINK_DRIVERS_CONN_CONN_HPP_

#include <cstddef>
#include <cstdint>
#include <new>
#include <span>

#include "link/drivers/conn/conn.h"
#include "link/drivers/conn/events.hpp"
#include "tpp/link.hpp"

namespace tpp::link {

/** The part of Storage that does not depend on the limits; use Storage<L>. */
class StorageBase {
 public:
  /** True while a link lives in this storage (a Connect or Use succeeded and it was not closed). @return true while a link lives in this storage (a Connect or Use succeeded and it was not closed) */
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
  /** The C connection: the operations of the transport and the time of the latest pump. The drivers bind the transport here (see Storage::bare). @return the C connection */
  tpp_link_conn& conn() { return conn_; }
  /** The link of this storage; null when empty. @return the link of this storage */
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
  /** The last words: closes l (reason 0) and offers the units it then gives, into tx, to the transport once each; the first refusal ends it. @param l the link @param tx the unit buffer */
  void say_goodbye(LinkBase& l, std::span<std::byte> tx) {
    const tpp_link_transport_ops& ops = conn_.ops;
    if (ops.send == nullptr || !l.close(0, conn_.last_ms).ok()) return;
    for (int i = 0; i < 4; ++i) {
      const Result<std::size_t> n = l.poll_send(tx, conn_.last_ms);
      if (!n || n.value() == 0 || ops.send(ops.user, reinterpret_cast<const std::uint8_t*>(tx.data()), static_cast<std::uint32_t>(n.value())) != TPP_LINK_OK) return;
    }
  }

  /** Gives the conn the source of nonces of the link, as tpp_link_conn_begin does in C: what its events step asks for at every UP. @param fn the nonce source */
  void set_nonce(std::uint32_t (*fn)()) {
    nonce_fn_ = fn;
    conn_.nonce = nullptr;
    conn_.nonce_user = nullptr;
    if (fn == nullptr) return;
    conn_.nonce = [](void* self) { return static_cast<StorageBase*>(self)->nonce_fn_(); };
    conn_.nonce_user = this;
  }

  tpp_link_conn conn_{};                     ///< The transport; its link is null, Storage owns the link.
  LinkBase* link_ = nullptr;                 ///< The link built in the storage, or null.
  void (*destroy_)(StorageBase&) = nullptr;  ///< Ends the link; set with link_.
  std::uint32_t (*nonce_fn_)() = nullptr;    ///< The nonce source of the link, behind conn_.nonce.
};

/** What a transport offers to LinkBase::pump: the operations of a conn. Always connected: the first pump starts the handshake (not with an events hook: events.hpp). */
class OpsTransport {
 public:
  /** Over the operations of a conn, which must outlive it. @param ops the operations of the conn */
  explicit OpsTransport(const tpp_link_transport_ops& ops) : ops_(ops) {}
  /** What the transport promises. @return what the transport promises */
  Facts facts() const {
    return {.mtu = ops_.mtu, .boundaries = (ops_.flags & TPP_LINK_T_BOUNDARIES) != 0, .integrity = (ops_.flags & TPP_LINK_T_INTEGRITY) != 0,
            .ordered = (ops_.flags & TPP_LINK_T_ORDERED) != 0, .reliable = (ops_.flags & TPP_LINK_T_RELIABLE) != 0};
  }
  /** Sends one unit: Ok or WouldBlock. @param unit the payload bytes @return Status::Ok, or the error as above */
  Status send(std::span<const std::byte> unit) {
    return Status::from_c(ops_.send(ops_.user, reinterpret_cast<const std::uint8_t*>(unit.data()), static_cast<std::uint32_t>(unit.size())));
  }
  /** Receives one unit or chunk; 0 bytes when none waits. @param buf the buffer @return the bytes received, 0 when none waits, or the error */
  Result<std::size_t> receive(std::span<std::byte> buf) {
    std::uint32_t n = 0;
    const std::int32_t rc = ops_.receive(ops_.user, reinterpret_cast<std::uint8_t*>(buf.data()), static_cast<std::uint32_t>(buf.size()), &n);
    if (rc != TPP_LINK_OK) return Status::from_c(rc);
    return std::size_t{n};
  }
  /** Always true while the conn exists. @return true */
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
  /** Builds the link in the bytes, for the factories: null (and nothing built) when the configuration is refused, with the reason in why. @param config the configuration @param facts the facts of the transport @param why receives the reason of a refusal @return the link, or null when the configuration is refused */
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
  /** The empty C connection for a driver's attach function, with the line buffer (one more wire unit, for serial) given to it. @return the empty C connection for a driver's attach function, with the line buffer (one more wire unit, for serial) given to it */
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
  /** A handle on the link of s, for the factories. @param s the storage of the link */
  explicit constexpr Connection(StorageBase* s) : s_(s) {}
  /** The link: publish, call, serve, on, state. Null once closed; check open() when in doubt. @return the link */
  LinkBase* operator->() const { return s_ == nullptr ? nullptr : s_->link(); }
  /** The link, as a reference; only while open(). @return the link, as a reference */
  LinkBase& operator*() const { return *s_->link(); }
  /** True while the link lives. @return true while the link lives */
  bool open() const { return s_ != nullptr && s_->in_use(); }
  /** Ok while the link lives, was initialised and took the latest unit size of its driver; InvalidArgument when it refused one (LinkBase::unit_status); BadState once closed. @return Status::Ok, or the error as above */
  Status status() const { return !open() ? Status(Status::BadState) : s_->link()->ok() ? s_->link()->unit_status() : s_->link()->status(); }
  /**
   * Moves the bytes between the link and the transport: receive, tick, send. Returns when to come back, in the caller's milliseconds (UINT64_MAX: only an event).
   * A driver with an events hook (Bluetooth) is followed as tpp_link_conn_step does (api.md section 7.1; events.hpp): its events first, UP starting the handshake with
   * the unit size it gives, DOWN ending the session, UNIT changing the unit size, then the pump and the events again, at most 16 rounds (then the result is now), and one more pump after the last events call that gave no event, so that a pump is the last call;
   * the first call starts nothing. A driver without the hook is up from the first call, as it was.
 @param now the time now, in ms @return when to come back, in the caller's ms */
  std::uint64_t pump(std::uint64_t now) const {
    if (!open()) return UINT64_MAX;
    tpp_link_conn& c = s_->conn();
    c.last_ms = now;
    OpsTransport t(c.ops);
    if (c.hooks != nullptr && c.hooks->events != nullptr) return detail::PumpEvents(c, *s_->link(), t, now);
    return s_->link()->pump(t, now);
  }
  /**
   * Sleeps until bytes may be there or until (the caller's milliseconds; UINT64_MAX: for ever), with the wait hook of the driver: Ok, also when it returns early,
   * never late. Unsupported, and nothing slept, when the driver has none (its Connect is then driven by pump alone); BadState once closed. Call it with the time
   * pump gave back: for (;;) { next = c.pump(tpp_os_now_ms()); c.wait(next); }.
 @param until the time to wake at the latest, in the caller's ms @return Status::Ok, or the error as above */
  Status wait(std::uint64_t until) const { return open() ? Status::from_c(tpp_link_conn_wait(&s_->conn(), until)) : Status(Status::BadState); }
  /**
   * Ends a wait that sleeps, or the next one, from outside (api.md section 7.2): from a task or from an interrupt handler, with no allocation and no lock beyond the OS
   * port's critical section. The wait returns Ok, as when it returns early; a wake that finds nobody waiting is kept and the next wait returns at once; two wakes before a
   * wait end one wait. Ok; Unsupported when the driver has no wake hook or was given no signal (wake_signal of udp, serial and memory; bare metal has none); BadState once
   * closed. In a handler keep a pointer to this Connection, set before the interrupt is enabled; closing while it runs is a race of the application: stop the interrupt first.
 @return Status::Ok, or the error as above */
  Status wake() const { return open() ? Status::from_c(tpp_link_conn_wake(&s_->conn())) : Status(Status::BadState); }
  /** Ends the link and closes what Connect opened (never what Use was given). Harmless twice; every copy of the handle is then closed. */
  void close() const {
    if (s_ != nullptr) s_->release();
  }

 private:
  StorageBase* s_ = nullptr;  ///< The storage; null for an empty handle.
};

}  // namespace tpp::link

#endif  // TPP_LINK_DRIVERS_CONN_CONN_HPP_
