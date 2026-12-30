// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/stream_table.hpp
 * StreamSlot and StreamTable: where the layer remembers the open streaming calls of one
 * link (spec.md section 7.7). The C core hands an item to a callback that only knows the
 * call id, so the layer keeps, per call, who handles its items and how many it has taken
 * but not yet consumed. The slots are an array inside Link<Limits>, sized at compile time
 * (sizes.hpp); no heap.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_STREAM_TABLE_HPP_
#define TPP_LINK_CPP_STREAM_TABLE_HPP_

#include "tpp/link/cpp/closure.hpp"

namespace tpp::link {

/** One open streaming call: at the callee a call served by a Kind::Stream entry (found by
 * id), at the caller a call whose reply items have a handler of their own. */
struct StreamSlot {
  /// At the caller: the thunk of the item handler; null at the callee (the handler table
  /// has it).
  HandlerFn fn = nullptr;
  Closure data{};  ///< At the caller: the item handler.
  /// The call, 1..65535; 0 while a caller slot waits for the id of its call.
  std::uint16_t call_id = 0;
  /// At the callee: the id of the method, the key into the handler table.
  std::uint16_t id = 0;
  /// Items the handler took that the layer has not yet consumed (at most 15, the largest
  /// window).
  std::uint8_t taken = 0;
  std::uint8_t retry_status = 0;  ///< The status of the Step::Failed to run again.
  /// True: the call is in the table of served calls, false: in the table of issued calls.
  bool callee : 1 = false;
  bool used : 1 = false;  ///< False for a free slot.
  /// 0, or the step that the handler refused with Busy or WouldBlock and that is run
  /// again at the next Ev::CanSend: 1 End, 2 Failed.
  std::uint8_t retry : 2 = 0;
  /// At the callee: a send of the reply stream answered WouldBlock and Step::Ready is
  /// owed at the next Ev::CanSend (one mark, however many sends).
  bool blocked : 1 = false;
};

/** The slots of a link, as a view on the array that Link<Limits> owns. */
class StreamTable {
 public:
  /** Uses the n slots at s. @param s the slots @param n the number of slots */
  void bind(StreamSlot* s, std::uint32_t n) {
    s_ = s, n_ = n;
  }
  /** How many slots there are; 0 when this link does not stream. @return how many slots
   * there are */
  std::uint32_t size() const {
    return n_;
  }
  /** The slot at index i, i < size(). @param i the index @return the slot at index i, i <
   * size() */
  StreamSlot& at(std::uint32_t i) {
    return s_[i];
  }
  /** The used slot of this call in the table of served calls (callee) or of issued calls,
   * or null. @param callee true for the table of served calls, false for issued calls
   * @param call_id the call @return the used slot of this call in the table of served
   * calls (callee) or of issued calls, or null */
  StreamSlot* find(bool callee, std::uint32_t call_id) {
    for (std::uint32_t i = 0; i < n_; ++i) {
      if (s_[i].used && s_[i].callee == callee && s_[i].call_id == call_id) {
        return &s_[i];
      }
    }
    return nullptr;
  }
  /** A free slot, cleared and marked used for this call (0: not known yet), or null when
   * all are used. @param callee true for the table of served calls, false for issued
   * calls @param call_id the call, 0 when not known yet @return a free slot, cleared and
   * marked used for this call */
  StreamSlot* take(bool callee, std::uint32_t call_id) {
    for (std::uint32_t i = 0; i < n_; ++i) {
      if (!s_[i].used) {
        s_[i] = StreamSlot{};
        s_[i].used = true, s_[i].callee = callee,
        s_[i].call_id = static_cast<std::uint16_t>(call_id);
        return &s_[i];
      }
    }
    return nullptr;
  }
  /** Marks the slot of this call, if there is one, as blocked: a send of its reply stream
   * was refused (StreamSlot::blocked). @param callee true for the table of served calls,
   * false for issued calls @param call_id the call */
  void mark_blocked(bool callee, std::uint32_t call_id) {
    if (StreamSlot* s = find(callee, call_id)) {
      s->blocked = true;
    }
  }
  /** Frees the slot of this call, if there is one. @param callee true for the table of
   * served calls, false for issued calls @param call_id the call */
  void release(bool callee, std::uint32_t call_id) {
    if (StreamSlot* s = find(callee, call_id)) {
      s->used = false;
    }
  }
  /** Frees every slot of the callee table or of the caller table. @param callee true for
   * the table of served calls, false for issued calls */
  void release_all(bool callee) {
    for (std::uint32_t i = 0; i < n_; ++i) {
      if (s_[i].callee == callee) {
        s_[i].used = false;
      }
    }
  }

 private:
  StreamSlot* s_ = nullptr;  ///< The array.
  std::uint32_t n_ = 0;      ///< Its length.
};

/** N slots of storage; none (and no byte) for N = 0. */
template <std::size_t N> struct StreamSlots {
  StreamSlot v[N]{};  ///< The slots.
  /// The first. @return the first slot of the storage
  StreamSlot* data() {
    return v;
  }
};

/** No slots: an empty member, which takes no bytes in a Link. */
template <> struct StreamSlots<0> {
  /// None. @return null
  StreamSlot* data() {
    return nullptr;
  }
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_STREAM_TABLE_HPP_
