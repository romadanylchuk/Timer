#include "haptics.h"

#include "pins.h"

bool Haptics::begin(TwoWire& wire) {
  pinMode(pins::DRV_EN, OUTPUT);
  digitalWrite(pins::DRV_EN, HIGH);  // harmless if the module has no EN pin
  delay(2);
  ok_ = drv_.begin(&wire);
  if (!ok_) return false;
  drv_.useERM();
  drv_.selectLibrary(1);  // ERM library A
  drv_.setMode(DRV2605_MODE_INTTRIG);
  awake_ = true;
  return true;
}

void Haptics::play(const cube::HapticPattern& p) {
  if (!ok_ || p.seq[0] == 0) return;
  if (!awake_) {
    drv_.setMode(DRV2605_MODE_INTTRIG);  // leaves standby
    awake_ = true;
  }
  drv_.stop();
  uint8_t slot = 0;
  for (; slot < 8 && p.seq[slot] != 0; ++slot) drv_.setWaveform(slot, p.seq[slot]);
  if (slot < 8) drv_.setWaveform(slot, 0);
  drv_.go();
}

void Haptics::standby() {
  if (!ok_) return;
  drv_.writeRegister8(DRV2605_REG_MODE, 0x40);  // STANDBY bit
  awake_ = false;
}
