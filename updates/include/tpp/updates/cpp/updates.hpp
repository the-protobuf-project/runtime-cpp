/** @file updates/include/tpp/updates/cpp/updates.hpp
 * The device core of the updates capability for C++: a handle over the C core, one member function for each function of core.h. It has no behaviour of its own (plan.md WP7): each
 * member calls the C function with the same arguments and gives back its result. The memory is the caller's; nothing is allocated; no exceptions. One thread of control.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_CPP_UPDATES_HPP_
#define TPP_UPDATES_CPP_UPDATES_HPP_

#include <cstdint>

#include "tpp/updates/cpp/types.hpp"

namespace tpp::updates {

/** The core in the caller's memory. A default handle is empty; Init fills it. */
class Updates {
 public:
  /** An empty handle. */
  Updates() = default;
  /** A handle over a core that the C functions made (for a mixed program). */
  explicit Updates(tpp_updates* core) : u_(core) {}

  /** Bytes of memory that Init needs for cfg; negative for a bad configuration. */
  static std::int32_t MemorySize(const Config& cfg) {
    const tpp_updates_config c = cfg.ToC();
    return tpp_updates_memory_size(&c);
  }
  /** Builds the core in memory (aligned to TPP_UPDATES_ALIGN, at least MemorySize bytes). Returns 0 or the error of tpp_updates_init; the handle is empty after an error. */
  std::int32_t Init(void* memory, std::uint32_t len, const Config& cfg) {
    const tpp_updates_config c = cfg.ToC();
    u_ = nullptr;
    return tpp_updates_init(memory, len, &c, &u_);
  }
  /** True when the handle holds a core. */
  explicit operator bool() const { return u_ != nullptr; }
  /** The core of the C functions. */
  tpp_updates* Handle() const { return u_; }

  /** tpp_updates_start: reads the journal and the boot info and applies the restore table. */
  std::int32_t Start() { return tpp_updates_start(u_); }
  /** tpp_updates_poll: at most one step; the time at which to run again. */
  std::uint64_t Poll() { return tpp_updates_poll(u_); }
  /** tpp_updates_status_get: the device's facts and the latest attempt. */
  Status GetStatus() {
    Status st = {};
    st.struct_size = sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
    (void)tpp_updates_status_get(u_, &st);
    return st;
  }
  /** tpp_updates_history_get: the index-th record of the history, newest first. */
  std::int32_t History(std::uint32_t index, Record* out) { return tpp_updates_history_get(u_, index, out); }
  /** tpp_updates_offer. */
  std::int32_t Offer(std::uint32_t attempt, const std::uint8_t* body, std::uint32_t body_len, std::uint32_t key_id, const std::uint8_t* sig, std::uint32_t sig_len,
                     std::uint32_t preferred_chunk, Reply* out) {
    return tpp_updates_offer(u_, attempt, body, body_len, key_id, sig, sig_len, preferred_chunk, out);
  }
  /** tpp_updates_upload_open. */
  std::int32_t UploadOpen(std::uint32_t attempt, Reply* out) { return tpp_updates_upload_open(u_, attempt, out); }
  /** tpp_updates_upload: one chunk. */
  std::int32_t Upload(std::uint32_t attempt, std::uint32_t offset, const std::uint8_t* data, std::uint32_t len) { return tpp_updates_upload(u_, attempt, offset, data, len); }
  /** tpp_updates_credit: the staging buffers that are free. */
  std::uint32_t Credit() const { return tpp_updates_credit(u_); }
  /** tpp_updates_apply: ACCEPTED leaves the state READY; the read-back runs in Poll and the outcome is read from Status. A repeat is ALREADY_ACCEPTED. */
  std::int32_t Apply(std::uint32_t attempt, std::uint32_t reboot_delay_ms, Reply* out) { return tpp_updates_apply(u_, attempt, reboot_delay_ms, out); }
  /** tpp_updates_confirm_trial. */
  std::int32_t Confirm(std::uint32_t attempt) { return tpp_updates_confirm_trial(u_, attempt); }
  /** tpp_updates_revert. */
  std::int32_t Revert(std::uint32_t attempt) { return tpp_updates_revert(u_, attempt); }
  /** tpp_updates_cancel. */
  std::int32_t Cancel(std::uint32_t attempt) { return tpp_updates_cancel(u_, attempt); }

 private:
  /** The core of the C functions, or null. */
  tpp_updates* u_ = nullptr;
};

}  // namespace tpp::updates

#endif  // TPP_UPDATES_CPP_UPDATES_HPP_
