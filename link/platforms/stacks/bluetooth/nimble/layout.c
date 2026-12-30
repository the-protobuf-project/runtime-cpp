// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/layout.c The codes of NimBLE as the port
 * reads them; see layout.h. The bytes and the arithmetic are the Bluetooth driver's
 * (link/drivers/bluetooth/layout.c). @ingroup link_stacks */
#include "link/platforms/stacks/bluetooth/nimble/layout.h"

#include "tpp/link/codes.h"

int32_t tpp_nimble_notified(int rc) {
    static const int32_t busy[] = {TPP_NIMBLE_E_EAGAIN, TPP_NIMBLE_E_ENOMEM,
                                   TPP_NIMBLE_E_EBUSY, TPP_NIMBLE_E_ENOMEM_EVT,
                                   TPP_NIMBLE_E_ESTALLED};
    return tpp_bt_notified(rc, busy, (uint32_t)(sizeof busy / sizeof busy[0]));
}

/** An HCI error code and its name. */
struct tpp_nimble_reason {
    uint16_t code;    /**< the HCI error code */
    const char *name; /**< its short name */
};

/** The HCI error codes (Core Specification Vol 1, Part F, section 1.3) that a disconnect
 * or a failed connection shows most, with their names. */
static const struct tpp_nimble_reason kReasons[] = {
    {0x05u, "authentication failure"},
    {0x06u, "pin or key missing"},
    {0x08u, "supervision timeout"},
    {0x13u, "remote user terminated"},
    {0x14u, "remote low resources"},
    {0x15u, "remote power off"},
    {0x16u, "local host terminated"},
    {0x1Au, "unsupported remote feature"},
    {0x1Fu, "unspecified"},
    {0x22u, "response timeout"},
    {0x28u, "instant passed"},
    {0x3Bu, "unacceptable parameters"},
    {0x3Du, "mic failure"},
    {0x3Eu, "failed to establish"},
};

const char *tpp_nimble_reason_name(int reason) {
    if (reason == 0) {
        return "none";
    }
    if (reason >= 0x200 && reason < 0x300) {
        for (uint32_t i = 0u; i < (uint32_t)(sizeof kReasons / sizeof kReasons[0]); i++) {
            if (kReasons[i].code == (uint16_t)(reason - 0x200)) {
                return kReasons[i].name;
            }
        }
    }
    return "other";
}

int32_t tpp_nimble_terminated(int rc) {
    if (rc == 0 || rc == TPP_NIMBLE_E_EALREADY) {
        return TPP_LINK_OK;
    }
    return rc == TPP_NIMBLE_E_ENOTCONN ? TPP_LINK_E_BAD_STATE : TPP_LINK_E_IO;
}
