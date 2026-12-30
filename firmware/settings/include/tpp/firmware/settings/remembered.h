// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/include/tpp/firmware/settings/remembered.h
 * The values that a device remembers over a power cut, for an application in plain C: a
 * handle for each field of the product's message Remembered. The generated NAME.app.h has
 * typed functions for each field over these; an owner uses those. Called on the runner's
 * task, as everything in app.h.
 * @ingroup fw_settings */
#ifndef TPP_FIRMWARE_REMEMBERED_H_
#define TPP_FIRMWARE_REMEMBERED_H_

#include <stdbool.h>
#include <stdint.h>

#include "tpp/link/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The functions of one type (private: the library fills it). */
typedef struct tpp_fw_remembered_ops tpp_fw_remembered_ops;

/** A handle on a value that is remembered. The generated application fills it. */
typedef struct tpp_fw_remembered {
    const tpp_fw_remembered_ops *ops; /**< Private: the functions of this type. */
    void *field;                      /**< Private: the value. */
} tpp_fw_remembered;

/**
 * Copies the value into *value, which has size bytes. False, and *value as it was, when
 there is none: nothing was kept, it was forgotten, or what the flash has does not
 * fit the type any more. False too for a NULL, an empty handle and a wrong size.
 @param field the remembered value @param value receives the value @param size its size
 @return false when there is none */
bool tpp_fw_remembered_get(const tpp_fw_remembered *field, void *value, uint32_t size);
/**
 * Remembers *value, which has size bytes, from now on. The flash follows once the value
 stood still for 2 s, and at most once in 10 s. 0, or INVALID_ARGUMENT for a NULL, an
 * empty handle and a wrong size.
 @param field the remembered value @param value the value @param size its size @return 0,
 or a negative Link code */
int32_t tpp_fw_remembered_keep(const tpp_fw_remembered *field, const void *value,
                               uint32_t size);
/** The same for a text with a 0 at its end. INVALID_ARGUMENT, and nothing changes, when
 * it does not fit. @param field the remembered value @param text the text, with a 0 at
 * its end @return 0, or a negative Link code */
int32_t tpp_fw_remembered_keep_text(const tpp_fw_remembered *field, const char *text);
/** Forgets the value: there is none from now on, also after a power cut. 0, or
 * INVALID_ARGUMENT for a NULL or an empty handle. @param field the remembered value
 * @return 0, or INVALID_ARGUMENT */
int32_t tpp_fw_remembered_forget(const tpp_fw_remembered *field);

#ifdef __cplusplus
}
#endif

#endif /* TPP_FIRMWARE_REMEMBERED_H_ */
