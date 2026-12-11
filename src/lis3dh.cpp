#include "lis3dh.h"

#include <Arduino.h>

namespace {
constexpr uint8_t WHO_AM_I = 0x0F;
constexpr uint8_t CTRL_REG1 = 0x20;
constexpr uint8_t CTRL_REG2 = 0x21;
constexpr uint8_t CTRL_REG3 = 0x22;
constexpr uint8_t CTRL_REG4 = 0x23;
constexpr uint8_t CTRL_REG5 = 0x24;
constexpr uint8_t CTRL_REG6 = 0x25;
constexpr uint8_t REFERENCE = 0x26;
constexpr uint8_t OUT_X_L = 0x28;
constexpr uint8_t INT1_CFG = 0x30;
constexpr uint8_t INT1_SRC = 0x31;
constexpr uint8_t INT1_THS = 0x32;
constexpr uint8_t INT1_DURATION = 0x33;
}  // namespace

void Lis3dh::wr(uint8_t reg, uint8_t val) {
  wire_->beginTransmission(addr_);
  wire_->write(reg);
  wire_->write(val);
  wire_->endTransmission();
}

uint8_t Lis3dh::rd(uint8_t reg) {
  wire_->beginTransmission(addr_);
  wire_->write(reg);
  if (wire_->endTransmission(false) != 0) return 0;
  if (wire_->requestFrom(addr_, static_cast<uint8_t>(1)) != 1) return 0;
  return wire_->read();
}

bool Lis3dh::begin(TwoWire& wire, uint8_t addr) {
  wire_ = &wire;
  const uint8_t candidates[2] = {addr, static_cast<uint8_t>(addr == 0x18 ? 0x19 : 0x18)};
  for (uint8_t a : candidates) {
    addr_ = a;
    for (int attempt = 0; attempt < 3; ++attempt) {
      const uint8_t id = rd(WHO_AM_I);
      Serial.printf("[lis3dh] 0x%02X WHO_AM_I=0x%02X\n", a, id);
      if (id == 0x33) return ok_ = true;
      delay(5);
    }
  }
  return ok_ = false;
}

void Lis3dh::configureActive() {
  if (!ok_) return;
  wr(INT1_CFG, 0x00);
  wr(CTRL_REG1, 0x57);  // 100 Hz, normal mode, XYZ on
  wr(CTRL_REG2, 0x00);  // no high-pass filter
  wr(CTRL_REG3, 0x00);  // no interrupts on INT1
  wr(CTRL_REG4, 0x98);  // BDU, +-4 g, high resolution (2 mg/LSB)
  wr(CTRL_REG5, 0x00);
  wr(CTRL_REG6, 0x00);
  scale_ = 0.002f;
  clearInterrupt();
}

bool Lis3dh::read(cube::Vec3& out) {
  if (!ok_) return false;
  wire_->beginTransmission(addr_);
  wire_->write(OUT_X_L | 0x80);  // auto-increment
  if (wire_->endTransmission(false) != 0) return false;
  if (wire_->requestFrom(addr_, static_cast<uint8_t>(6)) != 6) return false;
  int16_t raw[3];
  for (int i = 0; i < 3; ++i) {
    const uint8_t lo = wire_->read();
    const uint8_t hi = wire_->read();
    raw[i] = static_cast<int16_t>((hi << 8) | lo);
  }
  out.x = (raw[0] >> 4) * scale_;
  out.y = (raw[1] >> 4) * scale_;
  out.z = (raw[2] >> 4) * scale_;
  return true;
}

void Lis3dh::armWakeInterrupt(uint16_t thresholdMg) {
  if (!ok_) return;
  wr(CTRL_REG1, 0x2F);  // 10 Hz, low-power mode, XYZ on
  wr(CTRL_REG4, 0x80);  // BDU, +-2 g, no HR (16 mg per threshold LSB)
  wr(CTRL_REG2, 0x01);  // high-pass filter on the interrupt path -> reacts to change, not gravity
  wr(CTRL_REG3, 0x40);  // IA1 -> INT1
  wr(CTRL_REG5, 0x08);  // latch INT1 until INT1_SRC is read
  wr(CTRL_REG6, 0x00);  // active high
  int ths = thresholdMg / 16;
  if (ths < 1) ths = 1;
  if (ths > 127) ths = 127;
  wr(INT1_THS, static_cast<uint8_t>(ths));
  wr(INT1_DURATION, 0);
  rd(REFERENCE);        // reset the high-pass filter to the current position
  wr(INT1_CFG, 0x2A);   // OR of X/Y/Z high events
  delay(300);           // let the filter settle
  clearInterrupt();
}

void Lis3dh::clearInterrupt() {
  if (ok_) rd(INT1_SRC);
}

bool Lis3dh::healthy() {
  if (!ok_) return false;
  return rd(CTRL_REG1) == 0x57 && rd(CTRL_REG4) == 0x98;
}

void Lis3dh::rebootMemory() {
  if (!ok_) return;
  wr(CTRL_REG5, 0x80);
  delay(10);
}
