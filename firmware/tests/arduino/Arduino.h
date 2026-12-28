/**
 * @file Arduino.h
 * A small stand-in for the Arduino core of the ESP32-S3 on a computer: only what hw/arduino calls, with the numbers and the types of arduino-esp32 4.0.0. fake.cpp does
 * what the core's own source does, the surprises too, and fake.hpp lets a test look. It is not the core: it shows what our files ask for, not what a chip does.
 */
#ifndef TPP_TESTS_ARDUINO_H_
#define TPP_TESTS_ARDUINO_H_

#include <cstdint>

#define LOW 0x0
#define HIGH 0x1
#define INPUT 0x01
#define OUTPUT 0x03
#define INPUT_PULLUP 0x05
#define INPUT_PULLDOWN 0x09
#define OUTPUT_OPEN_DRAIN 0x13
#define DISABLED 0x00
#define RISING 0x01
#define FALLING 0x02
#define CHANGE 0x03
#define ARDUINO_ISR_ATTR

void pinMode(std::uint8_t pin, std::uint8_t mode);
void digitalWrite(std::uint8_t pin, std::uint8_t val);
int digitalRead(std::uint8_t pin);
void attachInterruptArg(std::uint8_t pin, void (*handler)(void*), void* arg, int mode);
void detachInterrupt(std::uint8_t pin);
void delay(std::uint32_t ms);

std::int8_t digitalPinToAnalogChannel(std::uint8_t pin);
std::int32_t analogReadMilliVolts(std::uint8_t pin);
std::uint16_t analogRead(std::uint8_t pin);

/// The clocks of the LEDC that matter here.
enum ledc_clk_cfg_t { LEDC_USE_APB_CLK = 4, LEDC_USE_XTAL_CLK = 10 };
bool ledcSetClockSource(ledc_clk_cfg_t source);
ledc_clk_cfg_t ledcGetClockSource();
bool ledcAttach(std::uint8_t pin, std::uint32_t freq, std::uint8_t resolution);
bool ledcWrite(std::uint8_t pin, std::uint32_t duty);
std::uint32_t ledcRead(std::uint8_t pin);
bool ledcDetach(std::uint8_t pin);

/// The critical section of FreeRTOS: the fake counts how deep it is.
struct portMUX_TYPE {
  int depth;  ///< How often it is held.
};
#define portMUX_INITIALIZER_UNLOCKED \
  { 0 }
void fake_enter(portMUX_TYPE* mux);
void fake_leave(portMUX_TYPE* mux);
#define portENTER_CRITICAL(m) fake_enter(m)
#define portEXIT_CRITICAL(m) fake_leave(m)
#define portENTER_CRITICAL_ISR(m) fake_enter(m)
#define portEXIT_CRITICAL_ISR(m) fake_leave(m)

#endif  // TPP_TESTS_ARDUINO_H_
