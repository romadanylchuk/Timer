// Cube timer firmware. Behaviour lives in lib/core (host-tested); this file wires
// it to the hardware: LIS3DH, DRV2605L, ST7789 display, battery ADC, Wi-Fi, deep sleep.

#include <Arduino.h>
#include <Wire.h>
#include <esp_sleep.h>

#include "app.h"
#include "color_battery.h"
#include "config_store.h"
#include "device.h"
#include "display.h"
#include "haptics.h"
#include "lis3dh.h"
#include "net.h"
#include "pins.h"

using namespace cube;

namespace {

Config cfg;
NetConfig netCfg;
App app;
Lis3dh imu;
Haptics haptics;
Display display;
Smoother battery(0.15f);
Vec3 accel;

uint32_t lastSampleMs = 0;
uint32_t lastRenderMs = 0;
uint32_t lastBattMs = 0;
uint8_t lowBattCount = 0;
uint32_t rebootAtMs = 0;
uint32_t overlayUntilMs = 0;
WifiState lastWifi = WifiState::Off;
bool wokeFromSleep = false;  // the IP is shown only after power-on / reset, not after standby

constexpr uint32_t kSampleMs = 10;   // 100 Hz
constexpr uint32_t kRenderMs = 50;   // 20 fps
constexpr uint32_t kBattMs = 1000;
constexpr uint32_t kImuCheckMs = 3000;
uint32_t lastImuCheckMs = 0;
uint16_t badSamples = 0;

float readBatteryVolts() {
  uint32_t mv = 0;
  for (int i = 0; i < 8; ++i) mv += analogReadMilliVolts(pins::BATT_ADC);
  return mv / 8.0f * 2.0f / 1000.0f * cfg.battCalibration;  // 100k/100k divider
}

// Frees a slave that holds SDA low after an interrupted transfer: clock SCL until SDA
// is released, then send a STOP condition.
void recoverI2cBus() {
  pinMode(pins::I2C_SDA, INPUT_PULLUP);
  pinMode(pins::I2C_SCL, OUTPUT_OPEN_DRAIN);
  digitalWrite(pins::I2C_SCL, HIGH);
  delayMicroseconds(10);
  for (int i = 0; i < 9 && digitalRead(pins::I2C_SDA) == LOW; ++i) {
    digitalWrite(pins::I2C_SCL, LOW);
    delayMicroseconds(10);
    digitalWrite(pins::I2C_SCL, HIGH);
    delayMicroseconds(10);
  }
  pinMode(pins::I2C_SDA, OUTPUT_OPEN_DRAIN);
  digitalWrite(pins::I2C_SDA, LOW);
  delayMicroseconds(10);
  digitalWrite(pins::I2C_SDA, HIGH);  // STOP: SDA rises while SCL is high
  delayMicroseconds(10);
  pinMode(pins::I2C_SDA, INPUT);
  pinMode(pins::I2C_SCL, INPUT);
  Serial.println("[i2c] bus recovery");
}

// Brings the accelerometer back after a brown-out or a stuck bus, without a reboot.
uint16_t imuRecoveries = 0;
bool recoverImu(const char* why) {
  ++imuRecoveries;
  Serial.printf("[lis3dh] recovery #%u: %s\n", imuRecoveries, why);
  if (imu.present()) {
    imu.rebootMemory();
    imu.configureActive();
    if (imu.healthy()) return true;
  }
  Wire.end();
  recoverI2cBus();
  Wire.begin(pins::I2C_SDA, pins::I2C_SCL, 400000);
  if (!imu.begin(Wire)) return false;
  imu.rebootMemory();
  imu.configureActive();
  return imu.healthy();
}

// Boot diagnostics: idle line levels (must be HIGH thanks to pull-ups) and an address scan.
void i2cDiagnostics() {
  pinMode(pins::I2C_SDA, INPUT);
  pinMode(pins::I2C_SCL, INPUT);
  delay(2);
  Serial.printf("[i2c] idle levels: SDA(GPIO%d)=%d SCL(GPIO%d)=%d\n", pins::I2C_SDA, digitalRead(pins::I2C_SDA),
                pins::I2C_SCL, digitalRead(pins::I2C_SCL));
  const int pairs[2][2] = {{pins::I2C_SDA, pins::I2C_SCL}, {pins::I2C_SCL, pins::I2C_SDA}};
  for (auto& p : pairs) {
    Wire.begin(p[0], p[1], 100000);
    Serial.printf("[i2c] scan SDA=%d SCL=%d:", p[0], p[1]);
    int found = 0;
    for (uint8_t a = 0x08; a < 0x78; ++a) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() == 0) {
        Serial.printf(" 0x%02X", a);
        ++found;
      }
    }
    Serial.println(found ? "" : " nothing");
    Wire.end();
  }
}

// Survives deep sleep: the axis the cube was lying on when it fell asleep from idleness.
// A wake-up on that same axis is just a bump and goes back to sleep. -1 = any face but standby wakes.
RTC_DATA_ATTR int8_t sleptOnAxis = -1;

[[noreturn]] void deepSleep(int8_t keepAxis = -1) {
  sleptOnAxis = keepAxis;
  Serial.printf("[power] deep sleep (keep axis %d)\n", keepAxis);
  Serial.flush();
  display.sleep();
  haptics.standby();
  net::shutdown();
  rgbLedWrite(pins::RGB_LED, 0, 0, 0);
  imu.armWakeInterrupt(cfg.wakeThresholdMg);
  for (int i = 0; i < 20 && digitalRead(pins::ACC_INT1) == HIGH; ++i) {
    imu.clearInterrupt();
    delay(20);
  }
  esp_sleep_enable_ext1_wakeup(1ULL << pins::ACC_INT1, ESP_EXT1_WAKEUP_ANY_HIGH);
  esp_deep_sleep_start();
  for (;;) {}
}

void onOtaProgress(int pct) {
  if (pct < 0) display.message("OTA", "failed", 0xFF1744);
  else display.message("OTA", "updating...", 0x40C4FF, pct);
}

// After a motion wake-up: if the display is still facing down, or the cube still lies on
// the face it fell asleep on from idleness, it was just a bump. Go straight back to sleep
// without starting the display and Wi-Fi.
void quickStandbyCheck() {
  const uint32_t until = millis() + cfg.faceStableMs + 300;
  while (millis() < until) {
    Vec3 a;
    if (imu.read(a)) app.update(a, millis());
    delay(kSampleMs);
  }
  if (app.role() == Role::Standby) deepSleep();
  if (sleptOnAxis >= 0 && app.stableAxis() == sleptOnAxis) deepSleep(sleptOnAxis);
  sleptOnAxis = -1;
}

}  // namespace

// ---- device.h: shared with the web server ----
namespace device {
App& app() { return ::app; }
const Config& config() { return cfg; }
NetConfig& netConfig() { return netCfg; }
void applyConfig(const Config& c) {
  cfg = c;
  store::save(cfg);
  ::app.setConfig(cfg);
  display.setBrightness(cfg.brightness);
}
float batteryVolts() { return battery.value(); }
int batteryPercent() { return cube::batteryPercent(battery.value()); }
Vec3 lastAccel() { return accel; }
bool imuOk() { return imu.present(); }
bool hapticsOk() { return haptics.present(); }
const char* wakeReason() { return wokeFromSleep ? "motion" : "power-on/reset"; }
uint16_t imuRecoveryCount() { return imuRecoveries; }
void playPattern(const HapticPattern& p) { haptics.play(p); }
void requestReboot(uint32_t delayMs) { rebootAtMs = millis() + delayMs; }
}  // namespace device

void setup() {
  Serial.begin(115200);
  rgbLedWrite(pins::RGB_LED, 0, 0, 0);
  pinMode(pins::ACC_INT1, INPUT);
  wokeFromSleep = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1;
  if (!wokeFromSleep) {
    delay(1500);  // give the USB serial monitor time to attach
    i2cDiagnostics();
  }
  store::load(cfg, netCfg);
  app.setConfig(cfg);

  bool imuOk = false;
  for (int round = 0; round < 3 && !imuOk; ++round) {
    if (round > 0) {
      Wire.end();
      recoverI2cBus();
    }
    Wire.begin(pins::I2C_SDA, pins::I2C_SCL, 400000);
    imuOk = imu.begin(Wire);
  }
  if (imuOk) imu.configureActive();
  if (imuOk && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1) quickStandbyCheck();

  const bool hapOk = haptics.begin(Wire);
  display.begin();
  display.setBrightness(cfg.brightness);

  battery.add(readBatteryVolts());
  Serial.printf("[boot] fw %s, LIS3DH %s, DRV2605L %s, battery %.2f V\n", FW_VERSION, imuOk ? "ok" : "MISSING",
                hapOk ? "ok" : "MISSING", battery.value());
  if (!imuOk) display.message("NO LIS3DH", "check I2C wiring", 0xFF1744);

  net::begin(netCfg, onOtaProgress);
}

void loop() {
  const uint32_t now = millis();

  if (now - lastSampleMs >= kSampleMs) {
    lastSampleMs = now;
    Vec3 a;
    const bool ok = imu.read(a);
    if (ok) {
      accel = a;
      app.update(a, now);
    }
    // Gravity never reads ~0 g for half a second: the chip lost its configuration or the bus.
    badSamples = (!ok || a.norm() < 0.2f) ? badSamples + 1 : 0;
  }

  if (badSamples > 50 || now - lastImuCheckMs >= kImuCheckMs) {
    lastImuCheckMs = now;
    if (badSamples > 50) recoverImu(imu.present() ? "no data" : "not found");
    else if (!imu.healthy()) recoverImu("registers lost");
    badSamples = 0;
  }

  HapticEvent ev;
  while (app.popHaptic(ev)) haptics.play(cfg.haptic[static_cast<int>(ev)]);

  if (now - lastBattMs >= kBattMs) {
    lastBattMs = now;
    const float v = battery.add(readBatteryVolts());
    // USB power without a battery reads ~0 V: never sleep because of that.
    lowBattCount = (v > 2.5f && v < cfg.cutoffV) ? lowBattCount + 1 : 0;
    if (lowBattCount >= 10 && !net::busy()) {
      display.message("LOW BATTERY", "charge me", 0xFF1744);
      delay(2500);
      deepSleep();
    }
  }

  net::loop(now, cfg.wifiIdleOffMin);

  // Show where the web page is whenever the network state changes.
  const WifiState ws = net::state();
  if (ws != lastWifi) {
    lastWifi = ws;
    if (ws == WifiState::Station && !wokeFromSleep) {
      display.message("Wi-Fi OK", net::address(), 0x00E676);
      overlayUntilMs = now + 5000;
    } else if (ws == WifiState::AccessPoint) {
      display.message(net::apName(), net::address(), 0x40C4FF);
      overlayUntilMs = now + 5000;
    }
  }

  const bool webOpen = net::pagePolledWithin(5000);
  if (app.standbyDue(now) && !webOpen && !net::busy()) deepSleep();
  if (app.idleSleepDue(now) && !webOpen && !net::busy()) deepSleep(static_cast<int8_t>(app.stableAxis()));

  if (rebootAtMs && static_cast<int32_t>(now - rebootAtMs) >= 0) ESP.restart();

  if (imu.present() && !net::busy() && static_cast<int32_t>(now - overlayUntilMs) >= 0 &&
      now - lastRenderMs >= kRenderMs) {
    lastRenderMs = now;
    Screen s;
    s.view = app.view(now);
    s.battV = battery.value();
    s.battPct = cube::batteryPercent(s.battV);
    s.battLow = s.battV > 2.5f && s.battV < cfg.lowBattV;
    s.wifi = net::state();
    s.liveAxis = app.liveAxis();
    s.standbyHeld = webOpen;
    s.cfg = &cfg;
    display.render(s, now);
  }
}
