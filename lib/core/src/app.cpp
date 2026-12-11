#include "app.h"

#include "color_battery.h"

namespace cube {

void App::setConfig(const Config& cfg) {
  cfg_ = cfg;
  faces_.configure(cfg.faceMaxAngleDeg, cfg.faceStableMs);
  GestureParams p;
  p.tiltStartDeg = cfg.tiltStartDeg;
  p.jerkStartG = cfg.jerkStartG;
  p.tiltRestDeg = cfg.tiltRestDeg;
  p.tiltToggleDeg = cfg.tiltToggleDeg;
  p.liftThresholdG = cfg.liftThresholdG;
  p.settleMs = cfg.settleMs;
  p.timeoutMs = cfg.gestureTimeoutMs;
  gestures_.setParams(p);
}

Role App::roleForAxis(int axis) const {
  if (axis < 0) return Role::None;
  for (int r = 0; r < kRoleCount; ++r) {
    if (cfg_.faceAxis[r] == axis) return static_cast<Role>(r);
  }
  return Role::None;
}

void App::update(const Vec3& a, uint32_t nowMs) {
  if (faces_.update(a, nowMs)) {
    const Role r = roleForAxis(faces_.stableAxis());
    if (r != role_) enterRole(r, nowMs);
  }
  // Any moment the cube is not lying cleanly on its face counts as movement.
  if (faces_.candidateAxis() != faces_.stableAxis()) stillSince_ = nowMs;

  if (role_ == Role::Stopwatch) {
    switch (gestures_.update(a, nowMs)) {
      case Gesture::Toggle:
        if (stopwatch_.running()) {
          stopwatch_.stop(nowMs);
          pushHaptic(HapticEvent::Stop);
        } else {
          stopwatch_.start(nowMs);
          pushHaptic(HapticEvent::Start);
        }
        break;
      case Gesture::Reset: {
        const bool keep = cfg_.resetKeepsRunning && stopwatch_.running();
        stopwatch_.stop(nowMs);
        stopwatch_.reset(nowMs);
        if (keep) stopwatch_.start(nowMs);
        lastMinute_ = 0;
        pushHaptic(HapticEvent::Reset);
        break;
      }
      default: break;
    }
    if (stopwatch_.running()) {
      const uint32_t minute = stopwatch_.elapsed(nowMs) / 60000;
      if (minute > lastMinute_) {
        lastMinute_ = minute;
        pushHaptic(HapticEvent::Minute);
      }
    }
  } else if (isTimer(role_) && countdown_.active()) {
    const uint32_t w = countdown_.wraps(nowMs);
    if (w > lastWraps_) {
      lastWraps_ = w;
      pushHaptic(HapticEvent::TimerZero);
    }
  }
}

void App::enterRole(Role r, uint32_t nowMs) {
  // Leaving a face stops what was running there.
  if (role_ == Role::Stopwatch) stopwatch_.stop(nowMs);
  countdown_.stop();

  role_ = r;
  roleSince_ = nowMs;

  if (r == Role::Stopwatch) {
    gestures_.reset();
    lastMinute_ = stopwatch_.elapsed(nowMs) / 60000;
    pushHaptic(HapticEvent::FaceChange);
  } else if (isTimer(r)) {
    countdown_.start(cfg_.timerSec[timerIndex(r)] * 1000u, nowMs);
    lastWraps_ = 0;
    pushHaptic(HapticEvent::FaceChange);
  }
}

bool App::standbyDue(uint32_t nowMs) const {
  return role_ == Role::Standby && static_cast<uint32_t>(nowMs - roleSince_) >= cfg_.standbyDelayMs;
}

bool App::idleSleepDue(uint32_t nowMs) const {
  if (cfg_.idleSleepMin == 0 || faces_.stableAxis() < 0) return false;
  if (role_ == Role::Stopwatch && stopwatch_.running()) return false;
  return static_cast<uint32_t>(nowMs - stillSince_) >= cfg_.idleSleepMin * 60000u;
}

View App::view(uint32_t nowMs) const {
  View v;
  v.role = role_;
  if (role_ != Role::None) v.rotation = cfg_.faceRotation[static_cast<int>(role_)] & 3;
  if (role_ == Role::Stopwatch) {
    v.timeMs = stopwatch_.elapsed(nowMs);
    v.running = stopwatch_.running();
    v.color = v.running ? cfg_.colorStopwatch : cfg_.colorPaused;
  } else if (isTimer(role_)) {
    v.periodMs = countdown_.period();
    v.timeMs = countdown_.remaining(nowMs);
    v.running = countdown_.active();
    v.progress = 1.0f - static_cast<float>(v.timeMs) / static_cast<float>(v.periodMs);
    v.color = blendHsv(cfg_.colorTimerStart, cfg_.colorTimerEnd, v.progress);
  }
  return v;
}

void App::pushHaptic(HapticEvent e) {
  const uint8_t next = (qTail_ + 1) % 8;
  if (next == qHead_) return;  // full: drop
  queue_[qTail_] = e;
  qTail_ = next;
}

bool App::popHaptic(HapticEvent& out) {
  if (qHead_ == qTail_) return false;
  out = queue_[qHead_];
  qHead_ = (qHead_ + 1) % 8;
  return true;
}

}  // namespace cube
