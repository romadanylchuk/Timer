#pragma once

#include <cstdint>

#include "app.h"

enum class WifiState : uint8_t { Off, Connecting, Station, AccessPoint };

struct Screen {
  cube::View view;
  int battPct = 0;
  float battV = 0;
  bool battLow = false;
  WifiState wifi = WifiState::Off;
  int liveAxis = -1;
  bool standbyHeld = false;  // display face down but kept awake by the web page
  const cube::Config* cfg = nullptr;
};

class Display {
 public:
  bool begin();
  void setBrightness(uint8_t percent);
  void render(const Screen& s, uint32_t nowMs);
  // Full-screen message, e.g. OTA progress or low battery. progress < 0 hides the bar.
  void message(const char* title, const char* line, uint32_t color, int progress = -1);
  void sleep();

 private:
  uint8_t rotation_ = 255;
};
