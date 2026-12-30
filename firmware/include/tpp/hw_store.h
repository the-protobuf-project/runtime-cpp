// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/include/tpp/hw_store.h
 * The store of the chip: small named values in flash that survive a restart and a power
 * loss. Four C functions beside tpp/hw.h, with the same rules: each returns 0 or a
 * negative Link code (tpp/link/codes.h), and none may be called from an interrupt. Only
 * the task of the runner calls them. A flash write can stop the processor for a time that
 * the chip gives, so write only what changed. The library puts a version and a check
 * value around every value (tpp/firmware/store/store.hpp); an application uses that and
 * not these functions.
 * @ingroup fw_api */
#ifndef TPP_HW_STORE_H_
#define TPP_HW_STORE_H_

#include <stdint.h>

#include "tpp/link/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The largest value in bytes. */
#define TPP_HW_STORE_VALUE_MAX 240u
/** The first key of an application. The keys below it are the library's
 * (tpp/firmware/store/store.hpp). */
#define TPP_HW_STORE_APP_KEY 64u
/** How many values the library keeps at most: the settings, the owner record, the hold
 * time of the claim, and USB or Bluetooth. The store keeps room for them. */
#define TPP_HW_STORE_LIBRARY_VALUES 4u
/** The largest key; keys are the numbers 1 to this one. A number has one meaning for
 * ever: it is never used again for something else. */
#define TPP_HW_STORE_KEY_MAX 65535u

/**
 * Reads the value of key into buffer. *len is the room in bytes before the call and the
 size of the value after it. NOT_FOUND when the key has no value;
 * BUFFER_TOO_SMALL when it does not fit (*len says its size, buffer is not written); IO
 when the store cannot be read; UNSUPPORTED when the chip has
 * none; INVALID_ARGUMENT for a NULL or a key outside 1 to TPP_HW_STORE_KEY_MAX.
 @param key the key @param buffer receives the value @param len the room in bytes before
 the call, the size of the value after it @return TPP_LINK_OK, or an error code as above
 */
int32_t tpp_hw_store_get(uint32_t key, void *buffer, uint32_t *len);

/**
 * Writes len bytes as the value of key; when it returns 0 the value is in flash. When the
 power goes in the middle, a later get gives the old value (or
 * NOT_FOUND when there was none) or the new one, never a mix, and no other key changes.
 WOULD_BLOCK when the store is full (the old value stays); IO when
 * the flash refuses; TOO_LARGE above TPP_HW_STORE_VALUE_MAX; UNSUPPORTED when the chip
 has none; INVALID_ARGUMENT for a NULL, a len of 0 or a bad key.
 * For a key from TPP_HW_STORE_APP_KEY on the store is full earlier: WOULD_BLOCK when the
 value would take the room that the library's own values need, so that an
 * application cannot make a claim impossible. A value that is there already may still be
 changed when it does not grow, also in a store that is too full already.
 @param key the key @param bytes the value @param len its length @return TPP_LINK_OK, or
 an error code as above */
int32_t tpp_hw_store_put(uint32_t key, const void *bytes, uint32_t len);

/** Removes the value of key; 0 also when it had none. After a power loss in the middle
 * the value is there or gone, never damaged. IO, UNSUPPORTED and INVALID_ARGUMENT as
 * above. @param key the key @return TPP_LINK_OK, or an error code as above */
int32_t tpp_hw_store_erase(uint32_t key);

/**
 * Finds the smallest key from first to last that has a value, good or not, also one that
 this program does not know: how a factory reset finds what an older firmware left.
 * 0 and *key; NOT_FOUND when none of them has one; IO, UNSUPPORTED and INVALID_ARGUMENT
 as above, the last one also when first is above last.
 @param first the first key to look at @param last the last key to look at @param key
 receives the key found @return TPP_LINK_OK, or an error code as above */
int32_t tpp_hw_store_next(uint32_t first, uint32_t last, uint32_t *key);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HW_STORE_H_ */
