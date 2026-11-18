#include "gesture.h"

namespace cube {

void GestureDetector::reset() {
  state_ = State::NoRest;
  settling_ = false;
  maxTilt_ = maxDev_ = 0;
}

Gesture GestureDetector::update(const Vec3& a, uint32_t nowMs) {
  const float n = a.norm();
  if (state_ == State::NoRest) {
    if (n > 0.8f && n < 1.2f) {
      rest_ = a;
      restNorm_ = n;
      state_ = State::Idle;
    }
    return Gesture::None;
  }

  const float tilt = angleDeg(a, rest_);
  const float dev = std::fabs(n - restNorm_);

  if (state_ == State::Idle) {
    if (tilt > p_.tiltStartDeg || dev > p_.jerkStartG) {
      state_ = State::Episode;
      episodeStart_ = nowMs;
      settling_ = false;
      maxTilt_ = tilt;
      maxDev_ = dev;
    } else {
      // Track slow drift of the resting vector.
      const float k = 0.02f;
      rest_.x += (a.x - rest_.x) * k;
      rest_.y += (a.y - rest_.y) * k;
      rest_.z += (a.z - rest_.z) * k;
      restNorm_ = rest_.norm();
    }
    return Gesture::None;
  }

  // Episode
  if (tilt > maxTilt_) maxTilt_ = tilt;
  if (dev > maxDev_) maxDev_ = dev;

  const bool atRest = tilt < p_.tiltRestDeg && dev < p_.jerkStartG * 0.5f;
  if (atRest) {
    if (!settling_) {
      settling_ = true;
      settleSince_ = nowMs;
    } else if (static_cast<uint32_t>(nowMs - settleSince_) >= p_.settleMs) {
      state_ = State::Idle;
      if (maxDev_ >= p_.liftThresholdG) return Gesture::Reset;
      if (maxTilt_ >= p_.tiltToggleDeg) return Gesture::Toggle;
      return Gesture::None;
    }
  } else {
    settling_ = false;
  }

  if (static_cast<uint32_t>(nowMs - episodeStart_) >= p_.timeoutMs) {
    // Carried around or put down crooked: take the current position as new rest.
    state_ = State::NoRest;
    settling_ = false;
  }
  return Gesture::None;
}

}  // namespace cube
