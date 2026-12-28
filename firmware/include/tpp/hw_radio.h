/**
 * @file hw_radio.h
 * One call for a program that starts a radio (Wi-Fi or Bluetooth) by itself or through Link. Only the implementation for the ESP32-S3 has it (hw/esp-idf/entropy.c, also
 * in the Arduino build); the simulated chip has no radio.
 */
#ifndef TPP_HW_RADIO_H_
#define TPP_HW_RADIO_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Call it just before a radio starts, after the runner's boot(). Until then the ADC feeds the random numbers that Link's nonce needs; ESP-IDF forbids that while a radio
 * is on, and the radio feeds them then. This call stops the ADC source for good: no later reading of an analog pin turns it on again. More calls do nothing. From the
 * task of the runner, never from an interrupt and never while another task reads an analog pin.
 */
void tpp_hw_radio_starts(void);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HW_RADIO_H_ */
