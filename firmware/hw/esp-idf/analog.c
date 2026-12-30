// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/analog.c
 * tpp_hw_adc_read_mv for the ESP32-S3 over the one-shot ADC driver of ESP-IDF 6.1
 * (esp_adc: adc_oneshot.h, adc_cali.h). Ran on a board with examples/parts; no
 * measurement at the pin is recorded.
 *
 * A unit (ADC1 or ADC2) and a calibration are made at the first read of a pin and kept;
 * the driver allocates then, our code does not. The attenuation is 12 dB (about 150 to
 * 3100 mV), 12 bits. The calibration is the curve fitting of the chip; when the eFuse has
 * no calibration data the result is an estimate (raw * 3100 / 4095). The SAR ADC is also
 * the entropy source that Link's nonce needs on a board with no radio
 * (tpp_hw_reset_reason starts it, chip.c): ESP-IDF requires it stopped while the ADC is
 * used, so a read pauses it, reads, and lets it go on, unless a radio feeds the random
 * numbers by now (entropy.c). ADC2 cannot be read while Wi-Fi runs [assumed].
 * @ingroup fw_hw */
#include <stdint.h>

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"
#include "sdkconfig.h"

#include "internal.h"
#include "tpp/hw_analog.h"

/** The most channels that are set up at the same time (ADC1 has 10, ADC2 10; pins 17 to
 * 20 are refused by the pin table). */
#define kSlots 20u
/** The attenuation of every channel: the widest range. */
#define kAtten ADC_ATTEN_DB_12
/** The full scale in millivolts at that attenuation, for the estimate without calibration
 * data. */
#define kFullScaleMv 3100

/** What one set up pin holds. */
typedef struct {
    uint32_t pin;           /**< The pin; only used when used is set. */
    int used;               /**< The slot is in use. */
    adc_unit_t unit;        /**< Its ADC unit. */
    adc_channel_t chan;     /**< Its channel. */
    adc_cali_handle_t cali; /**< Its calibration, or NULL. */
} slot_t;

/** The pins that read voltages, at most kSlots. */
static slot_t s_slot[kSlots];
/** The two ADC units, each made at the first pin of the unit. */
static adc_oneshot_unit_handle_t s_unit[2];

/** Turns an ESP-IDF answer into a Link code. @param err the answer @return OK,
 * INVALID_ARGUMENT, BUSY for a timeout or a wrong state, or IO */
static int32_t code_of(esp_err_t err) {
    if (err == ESP_OK) {
        return TPP_LINK_OK;
    }
    if (err == ESP_ERR_INVALID_ARG) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return err == ESP_ERR_TIMEOUT || err == ESP_ERR_INVALID_STATE ? TPP_LINK_E_BUSY
                                                                  : TPP_LINK_E_IO;
}

/** Makes the calibration of one channel; NULL when the chip has none to give. @param unit
 * the ADC unit @param chan the channel @return the calibration, or NULL */
static adc_cali_handle_t make_cali(adc_unit_t unit, adc_channel_t chan) {
    adc_cali_handle_t cali = NULL;
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    const adc_cali_curve_fitting_config_t cfg = {
        .unit_id = unit, .chan = chan, .atten = kAtten, .bitwidth = ADC_BITWIDTH_DEFAULT};
    if (adc_cali_create_scheme_curve_fitting(&cfg, &cali) != ESP_OK) {
        cali = NULL;
    }
#else
    (void)unit;
    (void)chan;
#endif
    return cali;
}

/** The slot of pin, made at the first use; NULL with *err set when there is none.
 * @param pin the pin @param err receives why there is none
 * @return the slot, or NULL */
static slot_t *slot_of(uint32_t pin, int32_t *err) {
    slot_t *free_slot = NULL;
    const adc_oneshot_chan_cfg_t ccfg = {.atten = kAtten,
                                         .bitwidth = ADC_BITWIDTH_DEFAULT};
    for (uint32_t i = 0; i < kSlots; ++i) {
        if (s_slot[i].used && s_slot[i].pin == pin) {
            /* tpp_hw_pin_setup may have made the pad digital since the last read: the
             * driver makes it analog again */
            if (tpp_idf_pin_mode(pin) == TPP_IDF_PIN_UNSET ||
                adc_oneshot_config_channel(s_unit[s_slot[i].unit], s_slot[i].chan,
                                           &ccfg) == ESP_OK) {
                return &s_slot[i];
            }
            *err = TPP_LINK_E_IO;
            return NULL;
        }
        if (!s_slot[i].used && free_slot == NULL) {
            free_slot = &s_slot[i];
        }
    }
    adc_unit_t unit;
    adc_channel_t chan;
    if (free_slot == NULL ||
        adc_oneshot_io_to_channel((int)pin, &unit, &chan) != ESP_OK) {
        *err = free_slot == NULL
                   ? TPP_LINK_E_BUSY
                   : TPP_LINK_E_UNSUPPORTED; /* no ADC channel on this pad */
        return NULL;
    }
    if (s_unit[unit] == NULL) {
        const adc_oneshot_unit_init_cfg_t ucfg = {.unit_id = unit,
                                                  .ulp_mode = ADC_ULP_MODE_DISABLE};
        if (adc_oneshot_new_unit(&ucfg, &s_unit[unit]) != ESP_OK) {
            s_unit[unit] = NULL;
            *err = TPP_LINK_E_IO;
            return NULL;
        }
    }
    if (adc_oneshot_config_channel(s_unit[unit], chan, &ccfg) != ESP_OK) {
        *err = TPP_LINK_E_IO;
        return NULL;
    }
    free_slot->pin = pin;
    free_slot->unit = unit;
    free_slot->chan = chan;
    free_slot->cali = make_cali(unit, chan);
    free_slot->used = 1;
    return free_slot;
}

/** tpp_hw_adc_read_mv on the ESP32-S3: see tpp/hw_analog.h. */
int32_t tpp_hw_adc_read_mv(uint32_t pin, uint32_t *mv) {
    if (!tpp_idf_pin_valid(pin) || mv == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_idf_entropy_pause(); /* ESP-IDF: the ADC source must be off while the ADC is used
                              */
    int32_t err = TPP_LINK_OK;
    slot_t *s = slot_of(pin, &err);
    int raw = 0;
    int value = 0;
    if (s != NULL) {
        err = code_of(adc_oneshot_read(s_unit[s->unit], s->chan, &raw));
        if (err == TPP_LINK_OK) {
            value = s->cali != NULL ? 0 : raw * kFullScaleMv / 4095;
            if (s->cali != NULL) {
                err = code_of(adc_cali_raw_to_voltage(s->cali, raw, &value));
            }
        }
    }
    tpp_idf_entropy_resume();
    if (err == TPP_LINK_OK) {
        *mv = value > 0 ? (uint32_t)value : 0u;
    }
    return err;
}
