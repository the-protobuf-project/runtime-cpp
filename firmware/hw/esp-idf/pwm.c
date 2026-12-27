/**
 * @file pwm.c
 * tpp_hw_pwm_setup and tpp_hw_pwm_write for the ESP32-S3 over the LEDC driver of ESP-IDF 6.1 (esp_driver_ledc, driver/ledc.h). Compiled, never run on a board.
 *
 * Each PWM pin has a timer and a channel of its own (slot i is timer i and channel i), so every pin may have its own frequency: kSlots pins at most, the chip has four
 * timers. The resolution is 10 bits, so the duty runs from 0 to 1024, where ledc.h says that 2**resolution is a steady high: the share in parts per thousand is
 * permille * 1024 / 1000, and 0 and 1000 are exact (steady low and steady high). The first channel setup for a pin gets the start duty, so the pad shows no other duty
 * from the moment the LEDC drives it; the level of the GPIO output register that tpp_hw_pin_setup wrote (the safe level) is what the pad shows before that.
 */
#include <stdint.h>

#include "driver/ledc.h"
#include "esp_err.h"

#include "internal.h"
#include "tpp/hw_analog.h"

/** The PWM pins at the same time: one for each of the four LEDC timers. */
#define kSlots 4u
/** The resolution of every timer, in bits. */
#define kBits LEDC_TIMER_10_BIT

/** What one PWM pin holds. */
typedef struct {
  uint32_t pin;   /**< The pin; only used when used is set. */
  int used;       /**< The slot is in use. */
} slot_t;

static slot_t s_slot[kSlots];

/** The duty register value for permille: 0 to 1024 (1024 is steady high). */
static uint32_t duty_of(uint32_t permille) { return (permille << kBits) / TPP_HW_PWM_FULL; }

/** tpp_hw_pwm_setup on the ESP32-S3: see tpp/hw_analog.h. */
int32_t tpp_hw_pwm_setup(uint32_t pin, uint32_t freq_hz, uint32_t start_permille) {
  if (!tpp_idf_pin_valid(pin) || freq_hz == 0 || freq_hz > TPP_HW_PWM_MAX_HZ || start_permille > TPP_HW_PWM_FULL) return TPP_LINK_E_INVALID_ARGUMENT;
  uint32_t at = kSlots;
  for (uint32_t i = 0; i < kSlots; ++i) {
    if (s_slot[i].used && s_slot[i].pin == pin) {
      at = i;
      break;
    }
    if (!s_slot[i].used && at == kSlots) at = i;
  }
  if (at == kSlots) return TPP_LINK_E_BUSY;
  const ledc_timer_config_t timer = {
      .speed_mode = LEDC_LOW_SPEED_MODE, .duty_resolution = kBits, .timer_num = (ledc_timer_t)at, .freq_hz = freq_hz, .clk_cfg = LEDC_AUTO_CLK};
  if (ledc_timer_config(&timer) != ESP_OK) return TPP_LINK_E_IO;
  const ledc_channel_config_t chan = {.gpio_num = (int)pin,
                                      .speed_mode = LEDC_LOW_SPEED_MODE,
                                      .channel = (ledc_channel_t)at,
                                      .timer_sel = (ledc_timer_t)at,
                                      .duty = duty_of(start_permille),
                                      .hpoint = 0};
  if (ledc_channel_config(&chan) != ESP_OK) return TPP_LINK_E_IO;
  s_slot[at].pin = pin;
  s_slot[at].used = 1;
  return TPP_LINK_OK;
}

/** tpp_hw_pwm_write on the ESP32-S3: see tpp/hw_analog.h. */
int32_t tpp_hw_pwm_write(uint32_t pin, uint32_t permille) {
  if (!tpp_idf_pin_valid(pin) || permille > TPP_HW_PWM_FULL) return TPP_LINK_E_INVALID_ARGUMENT;
  for (uint32_t i = 0; i < kSlots; ++i) {
    if (s_slot[i].used && s_slot[i].pin == pin) {
      if (ledc_set_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)i, duty_of(permille)) != ESP_OK) return TPP_LINK_E_IO;
      return ledc_update_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)i) == ESP_OK ? TPP_LINK_OK : TPP_LINK_E_IO;
    }
  }
  return TPP_LINK_E_BAD_STATE;
}
