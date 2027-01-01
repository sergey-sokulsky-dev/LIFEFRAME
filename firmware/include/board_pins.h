#pragma once

// Распиновка SEENGREAT ESP32-C6 E-Paper Driver Board (24-pin FPC).
// Переключатели на плате: S1 = ON (4-wire SPI), S2 = ON (0.47 Ohm RESE для UC8179).
namespace BoardPins {
constexpr int EPD_BUSY = 2;
constexpr int EPD_DC   = 3;
constexpr int EPD_MOSI = 4;
constexpr int EPD_CLK  = 5;
constexpr int EPD_RST  = 6;
constexpr int EPD_CS   = 7;
constexpr int USER_LED = 8;
constexpr int BOOT_BTN = 9;
constexpr int BAT_ADC  = 0; // BAT_ADC на плате SEENGREAT ESP32-C6
} // namespace BoardPins
