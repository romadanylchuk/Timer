// Host tests for the hardware-independent cube logic: pio test -e native
#include <unity.h>

#include "app.h"
#include "color_battery.h"
#include "face_detector.h"
#include "gesture.h"

using namespace cube;

namespace {

Vec3 v(float x, float y, float z) {
  Vec3 r;
  r.x = x; r.y = y; r.z = z;
  return r;
}

// Feed the same sample every 10 ms for `ms` milliseconds.
template <class F>
void feed(F&& f, const Vec3& a, uint32_t& now, uint32_t ms) {
  for (uint32_t end = now + ms; now < end; now += 10) f(a, now);
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_face_needs_stable_time() {
  FaceDetector d;
  d.configure(35, 400);
  uint32_t now = 0;
  auto f = [&](const Vec3& a, uint32_t t) { d.update(a, t); };
  feed(f, v(0, 0, 1), now, 300);
  TEST_ASSERT_EQUAL_INT(-1, d.stableAxis());
  feed(f, v(0, 0, 1), now, 200);
  TEST_ASSERT_EQUAL_INT(4, d.stableAxis());  // +Z
}

void test_face_ignores_tilt_on_same_face() {
  FaceDetector d;
  d.configure(35, 400);
  uint32_t now = 0;
  auto f = [&](const Vec3& a, uint32_t t) { d.update(a, t); };
  feed(f, v(0, 0, 1), now, 500);
  feed(f, v(0.6f, 0, 0.8f), now, 2000);  // tilted ~37 deg: between faces
  TEST_ASSERT_EQUAL_INT(4, d.stableAxis());
  feed(f, v(-1, 0, 0), now, 500);
  TEST_ASSERT_EQUAL_INT(1, d.stableAxis());  // -X
}

void test_face_ignores_motion() {
  FaceDetector d;
  d.configure(35, 400);
  uint32_t now = 0;
  auto f = [&](const Vec3& a, uint32_t t) { d.update(a, t); };
  feed(f, v(0, 0, 1.6f), now, 1000);  // shaken: not 1 g
  TEST_ASSERT_EQUAL_INT(-1, d.stableAxis());
}

void test_gesture_tilt_toggles() {
  GestureDetector g;
  g.setParams(GestureParams{});
  uint32_t now = 0;
  Gesture last = Gesture::None;
  auto f = [&](const Vec3& a, uint32_t t) {
    Gesture r = g.update(a, t);
    if (r != Gesture::None) last = r;
  };
  feed(f, v(0, 0, 1), now, 300);
  feed(f, v(0.5f, 0, 0.866f), now, 200);  // 30 deg tilt
  feed(f, v(0, 0, 1), now, 500);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Gesture::Toggle), static_cast<int>(last));
}

void test_gesture_lift_resets() {
  GestureDetector g;
  g.setParams(GestureParams{});
  uint32_t now = 0;
  Gesture last = Gesture::None;
  auto f = [&](const Vec3& a, uint32_t t) {
    Gesture r = g.update(a, t);
    if (r != Gesture::None) last = r;
  };
  feed(f, v(0, 0, 1), now, 300);
  feed(f, v(0, 0, 1.9f), now, 60);   // jerk up
  feed(f, v(0, 0, 0.3f), now, 100);  // decelerate
  feed(f, v(0, 0, 1.7f), now, 30);   // put down
  feed(f, v(0, 0, 1), now, 500);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Gesture::Reset), static_cast<int>(last));
}

void test_gesture_small_bump_ignored() {
  GestureDetector g;
  g.setParams(GestureParams{});
  uint32_t now = 0;
  Gesture last = Gesture::None;
  auto f = [&](const Vec3& a, uint32_t t) {
    Gesture r = g.update(a, t);
    if (r != Gesture::None) last = r;
  };
  feed(f, v(0, 0, 1), now, 300);
  feed(f, v(0.25f, 0, 0.97f), now, 100);  // ~14 deg
  feed(f, v(0, 0, 1), now, 500);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Gesture::None), static_cast<int>(last));
}

void test_color_blend_endpoints() {
  TEST_ASSERT_EQUAL_HEX32(0x00FF00, blendHsv(0x00FF00, 0xFF0000, 0));
  TEST_ASSERT_EQUAL_HEX32(0xFF0000, blendHsv(0x00FF00, 0xFF0000, 1));
  TEST_ASSERT_EQUAL_HEX32(0xFFFF00, blendHsv(0x00FF00, 0xFF0000, 0.5f));  // via yellow
}

void test_battery_percent() {
  TEST_ASSERT_EQUAL_INT(100, batteryPercent(4.25f));
  TEST_ASSERT_EQUAL_INT(0, batteryPercent(3.2f));
  TEST_ASSERT_EQUAL_INT(28, batteryPercent(3.70f));
}

struct AppHarness {
  App app;
  uint32_t now = 0;
  int haptics[kHapticEventCount] = {0};
  AppHarness() { app.setConfig(Config{}); }
  void hold(const Vec3& a, uint32_t ms) {
    for (uint32_t end = now + ms; now < end; now += 10) {
      app.update(a, now);
      HapticEvent e;
      while (app.popHaptic(e)) haptics[static_cast<int>(e)]++;
    }
  }
};

// Default axes: standby -Z, stopwatch +Z, timer1 +X (15 s), timer2 +Y (30 s).
void test_app_timer_face_loops_and_vibrates() {
  AppHarness h;
  h.hold(v(1, 0, 0), 500);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Role::Timer1), static_cast<int>(h.app.role()));
  h.hold(v(1, 0, 0), 31000);  // two full 15 s periods
  TEST_ASSERT_EQUAL_INT(2, h.haptics[static_cast<int>(HapticEvent::TimerZero)]);
  View vw = h.app.view(h.now);
  TEST_ASSERT_EQUAL_UINT32(15000, vw.periodMs);
  TEST_ASSERT_TRUE(vw.timeMs <= 15000 && vw.timeMs > 0);
}

void test_app_face_change_restarts_timer() {
  AppHarness h;
  h.hold(v(1, 0, 0), 5000);
  h.hold(v(0, 1, 0), 500);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Role::Timer2), static_cast<int>(h.app.role()));
  View vw = h.app.view(h.now);
  TEST_ASSERT_EQUAL_UINT32(30000, vw.periodMs);
  TEST_ASSERT_TRUE(vw.timeMs > 29000);
}

void test_app_stopwatch_minute_and_toggle() {
  AppHarness h;
  h.hold(v(0, 0, 1), 600);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Role::Stopwatch), static_cast<int>(h.app.role()));
  TEST_ASSERT_FALSE(h.app.view(h.now).running);
  h.hold(v(0.5f, 0, 0.866f), 200);  // tilt -> start
  h.hold(v(0, 0, 1), 500);
  TEST_ASSERT_TRUE(h.app.view(h.now).running);
  TEST_ASSERT_EQUAL_INT(1, h.haptics[static_cast<int>(HapticEvent::Start)]);
  h.hold(v(0, 0, 1), 61000);
  TEST_ASSERT_EQUAL_INT(1, h.haptics[static_cast<int>(HapticEvent::Minute)]);
  h.hold(v(0.5f, 0, 0.866f), 200);  // tilt -> stop
  h.hold(v(0, 0, 1), 500);
  TEST_ASSERT_FALSE(h.app.view(h.now).running);
  TEST_ASSERT_EQUAL_INT(1, h.haptics[static_cast<int>(HapticEvent::Stop)]);
}

void test_app_standby_after_delay() {
  AppHarness h;
  h.hold(v(0, 0, -1), 600);
  TEST_ASSERT_EQUAL_INT(static_cast<int>(Role::Standby), static_cast<int>(h.app.role()));
  TEST_ASSERT_FALSE(h.app.standbyDue(h.now));
  h.hold(v(0, 0, -1), 1600);
  TEST_ASSERT_TRUE(h.app.standbyDue(h.now));
}

void test_app_idle_sleep_after_10_min_on_timer_face() {
  AppHarness h;
  h.hold(v(1, 0, 0), 9 * 60000);
  TEST_ASSERT_FALSE(h.app.idleSleepDue(h.now));
  h.hold(v(1, 0, 0), 60000 + 500);
  TEST_ASSERT_TRUE(h.app.idleSleepDue(h.now));
}

void test_app_idle_timer_restarts_after_lift() {
  AppHarness h;
  h.hold(v(1, 0, 0), 9 * 60000);
  h.hold(v(0, 0, 1.8f), 200);  // picked up
  h.hold(v(1, 0, 0), 2 * 60000);
  TEST_ASSERT_FALSE(h.app.idleSleepDue(h.now));
}

void test_app_running_stopwatch_never_idles() {
  AppHarness h;
  h.hold(v(0, 0, 1), 600);
  h.hold(v(0.5f, 0, 0.866f), 200);  // tilt -> start
  h.hold(v(0, 0, 1), 11 * 60000);
  TEST_ASSERT_TRUE(h.app.view(h.now).running);
  TEST_ASSERT_FALSE(h.app.idleSleepDue(h.now));
}

void test_app_idle_sleep_disabled_with_zero() {
  AppHarness h;
  Config c;
  c.idleSleepMin = 0;
  h.app.setConfig(c);
  h.hold(v(1, 0, 0), 20 * 60000);
  TEST_ASSERT_FALSE(h.app.idleSleepDue(h.now));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_face_needs_stable_time);
  RUN_TEST(test_face_ignores_tilt_on_same_face);
  RUN_TEST(test_face_ignores_motion);
  RUN_TEST(test_gesture_tilt_toggles);
  RUN_TEST(test_gesture_lift_resets);
  RUN_TEST(test_gesture_small_bump_ignored);
  RUN_TEST(test_color_blend_endpoints);
  RUN_TEST(test_battery_percent);
  RUN_TEST(test_app_timer_face_loops_and_vibrates);
  RUN_TEST(test_app_face_change_restarts_timer);
  RUN_TEST(test_app_stopwatch_minute_and_toggle);
  RUN_TEST(test_app_standby_after_delay);
  RUN_TEST(test_app_idle_sleep_after_10_min_on_timer_face);
  RUN_TEST(test_app_idle_timer_restarts_after_lift);
  RUN_TEST(test_app_running_stopwatch_never_idles);
  RUN_TEST(test_app_idle_sleep_disabled_with_zero);
  return UNITY_END();
}
