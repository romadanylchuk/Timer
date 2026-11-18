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

float readBatteryVolts() {
  uint32_t mv = 0;
  for (int i = 0; i < 8; ++i) mv += analogReadMilliVolts(pins::BATT_ADC);
  return mv / 8.0f * 2.0f / 1000.0f * cfg.battCalibration;  // 100k/100k divider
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

[[noreturn]] void deepSleep() {
  Serial.println("[power] deep sleep");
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

// After a motion wake-up: if the display is still facing down it was just a bump,
// go straight back to sleep without starting the display and Wi-Fi.
void quickStandbyCheck() {
  const uint32_t until = millis() + cfg.faceStableMs + 300;
  while (millis() < until) {
    Vec3 a;
    if (imu.read(a)) app.update(a, millis());
    delay(kSampleMs);
  }
  if (app.role() == Role::Standby) deepSleep();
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
  Wire.begin(pins::I2C_SDA, pins::I2C_SCL, 400000);

  store::load(cfg, netCfg);
  app.setConfig(cfg);

  const bool imuOk = imu.begin(Wire);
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
    if (imu.read(a)) {
      accel = a;
      app.update(a, now);
    }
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
