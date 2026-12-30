// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/include/tpp/hw_radio.h
 * Two calls for a program that starts a radio (Wi-Fi or Bluetooth) by itself or through
 * Link. Only the implementation for the ESP32-S3 has it (hw/esp-idf/entropy.c, also in
 * the Arduino build); the simulated chip has no radio.
 * @ingroup fw_api */
#ifndef TPP_HW_RADIO_H_
#define TPP_HW_RADIO_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Call it just before a radio starts, after the runner's boot(). Until then the ADC feeds
 * the random numbers that Link's nonce needs; ESP-IDF forbids that while a radio is on,
 * and the radio feeds them then. This call stops the ADC source: no later reading of an
 * analog pin turns it on again. More calls do nothing. From the task of the runner, never
 * from an interrupt and never while another task reads an analog pin.
 */
void tpp_hw_radio_starts(void);

/**
 * Call it when the radio did not start after all and the program goes on without one
 * (tpp::fw::TransportChoice then takes the USB socket): the ADC feeds the random numbers
 * again, if it did before tpp_hw_radio_starts. The radio must be off: Link's Connect
 * stops the stack when it fails. Does nothing when no radio was announced. The same task.
 */
void tpp_hw_radio_failed(void);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HW_RADIO_H_ */
