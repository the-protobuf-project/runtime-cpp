// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/app_c_parts_owner.h The C half of app_c_parts_test: a lamp
 * whose knob sets the brightness and whose button switches it, as an owner writes it in
 * C11. @ingroup fw_app */
#ifndef TPP_FIRMWARE_TESTS_APP_C_PARTS_OWNER_H_
#define TPP_FIRMWARE_TESTS_APP_C_PARTS_OWNER_H_

#include "tpp/firmware/app/app.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The voltage of the knob at its end, in millivolts. */
#define LAMP_FULL_MV 3000u

/** The lamp: its parts and what the C code saw. */
typedef struct lamp {
    tpp_fw_button button; /**< Switches the lamp while it is held. */
    tpp_fw_analog knob;   /**< Sets the brightness. */
    tpp_fw_dimmer light;  /**< The light. */
    uint32_t presses;     /**< Presses seen. */
    uint32_t releases;    /**< Releases seen. */
    int32_t last;         /**< The code of the last step that failed, or 0. */
} lamp;

/** The button went down or came up: the light follows the knob while it is held, and goes
 * to its safe value after. */
void lamp_button(lamp *l, bool down);

#ifdef __cplusplus
}
#endif

#endif /* TPP_FIRMWARE_TESTS_APP_C_PARTS_OWNER_H_ */
