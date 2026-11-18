#pragma once

#include <Adafruit_DRV2605.h>
#include <Wire.h>

#include "config.h"

class Haptics {
 public:
  bool begin(TwoWire& wire);
  bool present() const { return ok_; }
  void play(const cube::HapticPattern& p);
  void standby();

 private:
  Adafruit_DRV2605 drv_;
  bool ok_ = false;
  bool awake_ = false;
};
