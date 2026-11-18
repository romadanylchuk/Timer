#pragma once
// Waveshare ESP32-C6-LCD-1.3 (schematic ESP32C6-1.3.pdf) + external modules, see docs/BRIEF.md.

namespace pins {
// Onboard LCD (ST7789V2, SPI)
constexpr int LCD_MOSI = 6;
constexpr int LCD_SCLK = 7;
constexpr int LCD_CS = 14;
constexpr int LCD_DC = 15;
constexpr int LCD_RST = 21;
constexpr int LCD_BL = 22;  // via MOSFET, HIGH = on, 100k pull-down on the gate
// Onboard WS2812B (strapping pin)
constexpr int RGB_LED = 8;
// External modules on the headers
constexpr int I2C_SDA = 20;
constexpr int I2C_SCL = 23;
constexpr int ACC_INT1 = 1;   // LIS3DH INT1, LP GPIO -> wakes from deep sleep
constexpr int DRV_EN = 2;     // DRV2605L EN (optional on the module)
constexpr int BATT_ADC = 3;   // 100k/100k divider from TP4056 OUT+
}  // namespace pins

#define FW_VERSION "1.0.0"
