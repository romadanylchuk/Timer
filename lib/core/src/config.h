#pragma once
// All user-tunable parameters. Defaults live here; the firmware persists the
// struct as JSON in NVS and the web UI edits it (see src/config_store.cpp).

#include <cstdint>

#include "core_types.h"

namespace cube {

// Up to 8 DRV2605L waveform slots. 1..123 = effect from the ERM library,
// 128..255 = pause of (value-128)*10 ms, 0 = end of sequence.
struct HapticPattern {
  uint8_t seq[8] = {0};
};

struct Config {
  // --- faces ---
  // Rest axis (0..5, see core_types.h) for every role, indexed by Role value.
  // Defaults assume the accelerometer is parallel to the display; calibrate via web.
  int8_t faceAxis[kRoleCount] = {5 /*standby -Z*/, 4 /*stopwatch +Z*/, 0 /*+X*/, 2 /*+Y*/, 1 /*-X*/, 3 /*-Y*/};
  // Display rotation 0..3 (x90 deg) for every role.
  uint8_t faceRotation[kRoleCount] = {0, 0, 0, 1, 2, 3};
  // Countdown period for Timer1..Timer4, seconds.
  uint32_t timerSec[kTimerCount] = {15, 30, 60, 120};

  // --- face detection ---
  float faceMaxAngleDeg = 35;     // how far from the axis still counts as lying on a face
  uint16_t faceStableMs = 400;    // orientation must hold this long before the mode changes
  uint16_t standbyDelayMs = 1500; // display face down this long -> deep sleep

  // --- stopwatch gestures (while lying on the back face) ---
  float tiltStartDeg = 12;    // a gesture starts when tilted more than this...
  float jerkStartG = 0.25f;   // ...or when |a| deviates from 1 g more than this
  float tiltRestDeg = 6;      // back at rest when tilt is below this
  float tiltToggleDeg = 20;   // tilt peak needed for start/stop
  float liftThresholdG = 0.6f;// |a| deviation peak that means "lifted and put down" -> reset
  uint16_t settleMs = 300;    // rest must hold this long to finish a gesture
  uint16_t gestureTimeoutMs = 4000;
  bool resetKeepsRunning = false;  // after reset: keep running from 0 instead of stopping

  // --- haptics ---
  HapticPattern haptic[kHapticEventCount] = {
      {{1, 0}},            // start: strong click
      {{10, 0}},           // stop: double click
      {{12, 0}},           // reset: triple click
      {{14, 0}},           // minute: strong buzz
      {{47, 140, 47, 0}},  // timer zero: buzz, 120 ms pause, buzz
      {{1, 0}},            // face change: strong click
  };

  // --- display ---
  uint32_t colorTimerStart = 0x00E676;  // countdown colour at the beginning (green)
  uint32_t colorTimerEnd = 0xFF1744;    // countdown colour at zero (red)
  uint32_t colorStopwatch = 0x40C4FF;
  uint32_t colorPaused = 0xFFC400;
  uint8_t brightness = 80;              // backlight, percent

  // --- power ---
  float battCalibration = 1.0f;  // multiply measured voltage
  float lowBattV = 3.50f;        // battery icon turns red
  float cutoffV = 3.35f;         // below this the cube goes to sleep
  uint16_t wakeThresholdMg = 160;// motion needed to wake from standby
  uint16_t idleSleepMin = 10;    // lying still on one face this long -> sleep until moved to another face (0 = never)
  uint16_t wifiIdleOffMin = 0;   // switch Wi-Fi off after N minutes without web requests (0 = never)
};

// Settings that are not part of the behaviour config (kept separately in NVS).
struct NetConfig {
  char ssid[33] = "";
  char pass[65] = "";
  char hostname[33] = "cubetimer";
  char apPass[65] = "cubetimer";   // password of the fallback access point (>= 8 chars)
  char otaPass[65] = "cubetimer";  // ArduinoOTA + /update page
};

}  // namespace cube
