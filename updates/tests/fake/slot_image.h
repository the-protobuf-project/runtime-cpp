// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake/slot_image.h What slot.c and slot_image.c share: the address
 * of the other slot and the slot functions on the image it holds (the tag, the read, the
 * erase). Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_FAKE_SLOT_IMAGE_H_
#define TPP_UPDATES_TESTS_FAKE_SLOT_IMAGE_H_

#include <stdint.h>

#include "updates/tests/fake/slot.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The flash address of the slot that is not running. */
static inline uint32_t fake_slot_base(const fake_slot *s) {
    return fake_boot_region(s->boot, 1u - s->boot->running) * s->region_bytes;
}

/** Slot tag: the first four bytes of the digest of the image in the other slot, or 0 when
 * it has none. user is the fake_slot. */
int32_t fake_slot_image_tag(void *user, uint32_t *tag);
/** Slot read: len bytes of the other slot at offset; InvalidArgument past its end. user
 * is the fake_slot. */
int32_t fake_slot_read(void *user, uint32_t offset, uint8_t *out, uint32_t len);
/** Slot erase: erases the other slot one erase unit at a time. user is the fake_slot. */
int32_t fake_slot_erase(void *user);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_FAKE_SLOT_IMAGE_H_ */
