#pragma once

#include <cstdint>

namespace cube {

// Blend two 0xRRGGBB colours through HSV (green -> yellow -> red, not muddy brown).
// t = 0 gives `from`, t = 1 gives `to`.
uint32_t blendHsv(uint32_t from, uint32_t to, float t);

// 0xRRGGBB -> RGB565 for the display.
inline uint16_t rgb565(uint32_t c) {
  return static_cast<uint16_t>(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c >> 3) & 0x001F));
}

// Li-ion open-circuit voltage -> percent (0..100), piecewise linear.
int batteryPercent(float volts);

// Exponential smoothing for noisy ADC readings.
class Smoother {
 public:
  explicit Smoother(float k = 0.2f) : k_(k) {}
  float add(float v) {
    value_ = has_ ? value_ + (v - value_) * k_ : v;
    has_ = true;
    return value_;
  }
  float value() const { return value_; }
  bool has() const { return has_; }

 private:
  float k_;
  float value_ = 0;
  bool has_ = false;
};

}  // namespace cube
