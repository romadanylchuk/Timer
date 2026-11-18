#pragma once

#include "core_types.h"

namespace cube {

enum class Gesture : uint8_t { None, Toggle, Reset };

struct GestureParams {
  float tiltStartDeg = 12;
  float jerkStartG = 0.25f;
  float tiltRestDeg = 6;
  float tiltToggleDeg = 20;
  float liftThresholdG = 0.6f;
  uint16_t settleMs = 300;
  uint16_t timeoutMs = 4000;
};

// Stopwatch gestures while the cube lies on its back face.
// A disturbance starts an "episode"; the episode ends when the cube is back at rest.
// Then: a big |a| deviation (lifted and put down) -> Reset, otherwise a tilt -> Toggle.
class GestureDetector {
 public:
  void setParams(const GestureParams& p) { p_ = p; }
  void reset();  // forget everything; the next sample becomes the rest vector
  Gesture update(const Vec3& a, uint32_t nowMs);

  bool inEpisode() const { return state_ == State::Episode; }

 private:
  enum class State : uint8_t { NoRest, Idle, Episode };
  GestureParams p_;
  State state_ = State::NoRest;
  Vec3 rest_;
  float restNorm_ = 1;
  uint32_t episodeStart_ = 0;
  uint32_t settleSince_ = 0;
  bool settling_ = false;
  float maxTilt_ = 0;
  float maxDev_ = 0;
};

}  // namespace cube
