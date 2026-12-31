// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/include/tpp/hw_identity.h
 * The identity area of tpp/hw.h: the factory id of the chip, which nothing on the device
 * can change, so that a factory reset keeps it. A feature grant names the one device it
 * is for by this id (docs/grants.md). On the ESP32-S3 it is the base MAC address that
 * Espressif wrote into the eFuses (hw/esp-idf/identity.c): read only, never written. The
 * simulated chip has a fixed TEST id (tpp/hw_sim_identity.hpp).
 * @ingroup fw_api */
#ifndef TPP_HW_IDENTITY_H_
#define TPP_HW_IDENTITY_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The bytes of a device id: the 6 bytes of a MAC address fit, followed by zeros. */
#define TPP_HW_DEVICE_ID_SIZE 16u

/**
 * Writes the factory id of the chip into out: on the ESP32-S3 its 6-byte base MAC, then
 * 10 zero bytes. The same 16 bytes at every call and after every reset.
 * @param out receives TPP_HW_DEVICE_ID_SIZE bytes
 * @return TPP_LINK_OK, or TPP_LINK_E_IO when the chip cannot say (out is then zero)
 */
int32_t tpp_hw_device_id(uint8_t out[TPP_HW_DEVICE_ID_SIZE]);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HW_IDENTITY_H_ */
