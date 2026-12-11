#pragma once
// Minimal LIS3DH driver: 100 Hz reads while awake, motion wake-up interrupt for deep sleep.

#include <Wire.h>

#include "core_types.h"

class Lis3dh {
 public:
  bool begin(TwoWire& wire, uint8_t addr = 0x18);
  bool present() const { return ok_; }
  void configureActive();                      // 100 Hz, high resolution, +-4 g, no interrupts
  bool read(cube::Vec3& out);                  // acceleration in g
  void armWakeInterrupt(uint16_t thresholdMg); // 10 Hz low power, INT1 goes HIGH on motion (latched)
  void clearInterrupt();
  // Active-mode registers still hold what configureActive() wrote. After a brown-out the
  // chip comes back in power-down mode with zeroed outputs while still answering on I2C.
  bool healthy();
  void rebootMemory();  // CTRL_REG5 BOOT: reload the chip's trimming from its internal memory

 private:
  void wr(uint8_t reg, uint8_t val);
  uint8_t rd(uint8_t reg);
  TwoWire* wire_ = nullptr;
  uint8_t addr_ = 0x18;
  bool ok_ = false;
  float scale_ = 0.002f;  // g per LSB after >>4
};
