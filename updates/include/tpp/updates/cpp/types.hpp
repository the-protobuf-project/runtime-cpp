// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/include/tpp/updates/cpp/types.hpp
 * The plain types of the C++ face of the updates capability: the states, the decisions, the configuration. The platform tables are the C ones of platform.h, app.h and crypto.h (an
 * adaptor for ESP-IDF or Zephyr is C, and so is the function table of the application's crypto): the C++ face has no platform and no behaviour of its own, it calls the C core.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_CPP_TYPES_HPP_
#define TPP_UPDATES_CPP_TYPES_HPP_

#include <cstdint>

#include "tpp/updates/core.h"

namespace tpp::updates {

/** The state of an attempt (messages.md, UpdateState): the same numbers as tpp_updates_state. */
enum class State : std::uint8_t {
  Idle = TPP_UPDATES_STATE_IDLE,                ///< No active attempt.
  Offered = TPP_UPDATES_STATE_OFFERED,          ///< An offer was accepted; no byte received.
  Downloading = TPP_UPDATES_STATE_DOWNLOADING,  ///< Receiving the image.
  Verifying = TPP_UPDATES_STATE_VERIFYING,      ///< All bytes are in; the digest is checked.
  Ready = TPP_UPDATES_STATE_READY,              ///< The digest matched; nothing boots from the slot yet.
  Switching = TPP_UPDATES_STATE_SWITCHING,      ///< Being marked for one trial boot.
  Trial = TPP_UPDATES_STATE_TRIAL,              ///< The new image runs once, not yet confirmed.
  Confirmed = TPP_UPDATES_STATE_CONFIRMED,      ///< End: the new image is permanent.
  RolledBack = TPP_UPDATES_STATE_ROLLED_BACK,   ///< End: the old image runs again.
  Failed = TPP_UPDATES_STATE_FAILED,            ///< End: the attempt ended before the switch.
};

/** The answer of an offer, an upload start or an apply: the same numbers as tpp_updates_decision. */
enum class Decision : std::uint8_t {
  Accepted = TPP_UPDATES_DECISION_ACCEPTED,                 ///< Taken now.
  AlreadyAccepted = TPP_UPDATES_DECISION_ALREADY_ACCEPTED,  ///< Taken before.
  Refused = TPP_UPDATES_DECISION_REFUSED,                   ///< A policy refusal; the reason says which.
};

/** True for the states that end an attempt. @param s the state @return true for the states that end an attempt */
constexpr bool IsEnd(State s) {
  return s == State::Confirmed || s == State::RolledBack || s == State::Failed;
}

/** The version of an image. */
using Version = tpp_updates_version;
/** The answer of an offer, of the opening of an upload and of an apply. */
using Reply = tpp_updates_reply;
/** What InspectUpdateStatus reports. */
using Status = tpp_updates_status;
/** A record of the journal or of the history. */
using Record = tpp_updates_record;

/** What one core needs: the six C tables (as in platform.h, app.h, crypto.h) and the settings. Fields are public; defaults are those of the C core. */
struct Config {
  const tpp_updates_boot_ops* boot = nullptr;      ///< Which image runs, trial, confirm.
  const tpp_updates_slot_ops* slot = nullptr;      ///< The slot that receives the image.
  const tpp_updates_store_ops* store = nullptr;    ///< The journal, the history and the manifest.
  const tpp_updates_crypto_ops* crypto = nullptr;  ///< Digest and signature check.
  const tpp_updates_clock_ops* clock = nullptr;    ///< Milliseconds since boot.
  const tpp_updates_hooks* hooks = nullptr;        ///< What the application decides.
  std::uint8_t product_id[16] = {};                ///< The build family.
  std::uint8_t audience_id[16] = {};               ///< This device's audience id, or zeros.
  std::uint32_t hw_rev = 0;                        ///< Hardware revision, 0 to 31.
  std::uint32_t staging_count = 2;                 ///< S, the staging buffers (1 to 8).
  std::uint32_t max_chunk = 192;                   ///< The largest chunk: a multiple of 16, 16 to 240.
  tpp_updates_confirm confirm = {};                ///< The settings of the confirm.

  /** The same as the C configuration that tpp_updates_init takes. @return the C configuration */
  tpp_updates_config ToC() const {
    tpp_updates_config c = {};
    c.struct_size = sizeof c, c.abi_version = TPP_UPDATES_ABI_VERSION;
    c.boot = boot, c.slot = slot, c.store = store, c.crypto = crypto, c.clock = clock, c.hooks = hooks;
    for (int i = 0; i < 16; ++i) {
      c.product_id[i] = product_id[i], c.audience_id[i] = audience_id[i];
    }
    c.hw_rev = hw_rev, c.staging_count = staging_count, c.max_chunk = max_chunk, c.confirm = confirm;
    return c;
  }
};

}  // namespace tpp::updates

#endif  // TPP_UPDATES_CPP_TYPES_HPP_
