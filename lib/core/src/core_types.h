#pragma once
// Hardware-independent types shared by the cube logic. No Arduino headers here:
// this library is also compiled and unit-tested on the host (`pio test -e native`).

#include <cmath>
#include <cstdint>

namespace cube {

// Acceleration in g. At rest the vector points UP (reaction to gravity), length ~1.
struct Vec3 {
  float x = 0, y = 0, z = 0;
  float norm() const { return std::sqrt(x * x + y * y + z * z); }
  float component(int axisIndex) const;  // signed component for axis index 0..5
};

// Axis index: 0=+X 1=-X 2=+Y 3=-Y 4=+Z 5=-Z.
// For a resting cube the "rest axis" is the axis along which the accelerometer
// reads about +1 g. Each face of the cube maps to exactly one rest axis.
constexpr int kAxisCount = 6;
const char* axisName(int axisIndex);

// Role of the face the cube is lying on (the bottom face).
enum class Role : uint8_t {
  Standby = 0,    // display facing down
  Stopwatch = 1,  // back face down, display facing up
  Timer1 = 2,
  Timer2 = 3,
  Timer3 = 4,
  Timer4 = 5,
  None = 255,     // not mapped / not lying flat yet
};
constexpr int kRoleCount = 6;
constexpr int kTimerCount = 4;
inline bool isTimer(Role r) { return r >= Role::Timer1 && r <= Role::Timer4; }
inline int timerIndex(Role r) { return static_cast<int>(r) - static_cast<int>(Role::Timer1); }
const char* roleKey(Role r);  // stable ASCII key for JSON / web

enum class HapticEvent : uint8_t {
  Start = 0,
  Stop,
  Reset,
  Minute,
  TimerZero,
  FaceChange,
  Count,
};
constexpr int kHapticEventCount = static_cast<int>(HapticEvent::Count);
const char* hapticKey(HapticEvent e);

float angleDeg(const Vec3& a, const Vec3& b);

}  // namespace cube
