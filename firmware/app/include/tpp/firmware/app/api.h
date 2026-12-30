// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/include/tpp/firmware/app/api.h
 * The API number of the firmware library: the one number that ties the code a generator
 * writes to this library.
 * @ingroup fw_app */
#ifndef TPP_FIRMWARE_API_H_
#define TPP_FIRMWARE_API_H_

/**
 * The API number. It is not a version: it goes up when the shape that generated code and
 * the library share changes (the names of the base classes, the hooks the application may
 * have, the wiring table, the hw functions). Generated files check it with a
 * static_assert.
 */
#define TPP_FW_API 1

#endif /* TPP_FIRMWARE_API_H_ */
