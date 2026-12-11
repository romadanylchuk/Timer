#pragma once
// The cube's behaviour, independent of hardware. Feed accelerometer samples,
// read back what to show and which vibrations to play.

#include "config.h"
#include "core_types.h"
#include "face_detector.h"
#include "gesture.h"
#include "timers.h"

namespace cube {

struct View {
  Role role = Role::None;
  uint32_t timeMs = 0;     // stopwatch: elapsed; timer: remaining in the current period
  uint32_t periodMs = 0;   // timer period (0 for stopwatch)
  float progress = 0;      // timer: elapsed fraction of the period, 0..1
  bool running = false;
  uint32_t color = 0xFFFFFF;  // 0xRRGGBB for the digits
  uint8_t rotation = 0;
};

class App {
 public:
  void setConfig(const Config& cfg);
  const Config& config() const { return cfg_; }

  void update(const Vec3& a, uint32_t nowMs);

  Role role() const { return role_; }
  int liveAxis() const { return faces_.candidateAxis(); }
  int stableAxis() const { return faces_.stableAxis(); }
  Role roleForAxis(int axis) const;

  // True once the display has been facing down for standbyDelayMs.
  bool standbyDue(uint32_t nowMs) const;

  // True once the cube has lain still on one face for idleSleepMin minutes.
  // A running stopwatch never counts as idle (sleeping would lose the time).
  bool idleSleepDue(uint32_t nowMs) const;

  View view(uint32_t nowMs) const;

  // Vibration queue (small ring buffer).
  bool popHaptic(HapticEvent& out);

 private:
  void enterRole(Role r, uint32_t nowMs);
  void pushHaptic(HapticEvent e);

  Config cfg_;
  FaceDetector faces_;
  GestureDetector gestures_;
  Stopwatch stopwatch_;
  LoopCountdown countdown_;
  Role role_ = Role::None;
  uint32_t roleSince_ = 0;
  uint32_t stillSince_ = 0;  // last time the cube was lifted, tilted or moved to another face
  uint32_t lastMinute_ = 0;
  uint32_t lastWraps_ = 0;

  HapticEvent queue_[8];
  uint8_t qHead_ = 0, qTail_ = 0;
};

}  // namespace cube
