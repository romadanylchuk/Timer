#include "core_types.h"

namespace cube {

float Vec3::component(int axisIndex) const {
  float v = 0;
  switch (axisIndex / 2) {
    case 0: v = x; break;
    case 1: v = y; break;
    default: v = z; break;
  }
  return (axisIndex % 2 == 0) ? v : -v;
}

const char* axisName(int axisIndex) {
  static const char* names[] = {"+X", "-X", "+Y", "-Y", "+Z", "-Z"};
  if (axisIndex < 0 || axisIndex >= kAxisCount) return "?";
  return names[axisIndex];
}

const char* roleKey(Role r) {
  switch (r) {
    case Role::Standby: return "standby";
    case Role::Stopwatch: return "stopwatch";
    case Role::Timer1: return "timer1";
    case Role::Timer2: return "timer2";
    case Role::Timer3: return "timer3";
    case Role::Timer4: return "timer4";
    default: return "none";
  }
}

const char* hapticKey(HapticEvent e) {
  switch (e) {
    case HapticEvent::Start: return "start";
    case HapticEvent::Stop: return "stop";
    case HapticEvent::Reset: return "reset";
    case HapticEvent::Minute: return "minute";
    case HapticEvent::TimerZero: return "timerZero";
    case HapticEvent::FaceChange: return "faceChange";
    default: return "?";
  }
}

float angleDeg(const Vec3& a, const Vec3& b) {
  const float na = a.norm(), nb = b.norm();
  if (na < 1e-6f || nb < 1e-6f) return 180.0f;
  float c = (a.x * b.x + a.y * b.y + a.z * b.z) / (na * nb);
  if (c > 1) c = 1;
  if (c < -1) c = -1;
  return std::acos(c) * 57.29578f;
}

}  // namespace cube
