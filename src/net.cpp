#include "net.h"

#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <HTTPUpdateServer.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>

#include "config_store.h"
#include "device.h"
#include "pins.h"
#include "web_page.h"

using namespace cube;

namespace net {
namespace {

WebServer server(80);
HTTPUpdateServer updater;
NetConfig cfg;
OtaProgressFn otaCb = nullptr;

bool wifiOn = false;
bool apOn = false;
bool servicesStarted = false;
bool otaActive = false;
uint32_t staStartMs = 0;
uint32_t lastRequestMs = 0;
uint32_t lastPollMs = 0;
char apSsid[24] = "";
constexpr uint32_t kStaTimeoutMs = 15000;

void touch() { lastRequestMs = millis(); }

void sendJson(JsonDocument& doc, int code = 200) {
  String out;
  serializeJson(doc, out);
  server.send(code, "application/json", out);
}

void sendError(int code, const char* msg) {
  JsonDocument doc;
  doc["error"] = msg;
  sendJson(doc, code);
}

void sendConfig() {
  JsonDocument doc;
  store::toJson(device::config(), doc["config"].to<JsonObject>());
  store::netToJson(device::netConfig(), doc["net"].to<JsonObject>());
  sendJson(doc);
}

bool parseBody(JsonDocument& doc) {
  if (!server.hasArg("plain")) return false;
  return !deserializeJson(doc, server.arg("plain"));
}

Role roleFromKey(const String& key) {
  for (int r = 0; r < kRoleCount; ++r) {
    if (key == roleKey(static_cast<Role>(r))) return static_cast<Role>(r);
  }
  return Role::None;
}

void handleState() {
  touch();
  lastPollMs = millis();
  const uint32_t now = millis();
  App& app = device::app();
  const View v = app.view(now);
  const Vec3 a = device::lastAccel();
  JsonDocument doc;
  doc["fw"] = FW_VERSION;
  doc["uptime"] = now / 1000;
  doc["boot"] = device::wakeReason();
  doc["imu"] = device::imuOk();
  doc["haptics"] = device::hapticsOk();
  doc["imuRecoveries"] = device::imuRecoveryCount();
  doc["role"] = roleKey(v.role);
  doc["liveAxis"] = app.liveAxis();
  doc["liveAxisName"] = axisName(app.liveAxis());
  doc["liveRole"] = roleKey(app.roleForAxis(app.liveAxis()));
  doc["timeMs"] = v.timeMs;
  doc["periodMs"] = v.periodMs;
  doc["running"] = v.running;
  JsonArray acc = doc["accel"].to<JsonArray>();
  acc.add(a.x);
  acc.add(a.y);
  acc.add(a.z);
  doc["battV"] = device::batteryVolts();
  doc["battPct"] = device::batteryPercent();
  JsonObject w = doc["wifi"].to<JsonObject>();
  w["sta"] = WiFi.status() == WL_CONNECTED;
  w["ip"] = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  w["ssid"] = WiFi.status() == WL_CONNECTED ? WiFi.SSID() : String("");
  w["rssi"] = WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0;
  w["ap"] = apOn;
  sendJson(doc);
}

void handleConfigPost() {
  touch();
  JsonDocument doc;
  if (!parseBody(doc)) return sendError(400, "bad json");
  Config c = device::config();
  store::fromJson(doc.as<JsonObjectConst>(), c);
  device::applyConfig(c);
  sendConfig();
}

// Assign the axis the cube currently rests on to a role; swap with the role that had it.
void handleCalibrate() {
  touch();
  const Role role = roleFromKey(server.arg("role"));
  if (role == Role::None) return sendError(400, "unknown role");
  const int axis = device::app().liveAxis();
  if (axis < 0) return sendError(409, "cube is not lying still on a face");
  Config c = device::config();
  const int r = static_cast<int>(role);
  for (int i = 0; i < kRoleCount; ++i) {
    if (i != r && c.faceAxis[i] == axis) c.faceAxis[i] = c.faceAxis[r];
  }
  c.faceAxis[r] = static_cast<int8_t>(axis);
  device::applyConfig(c);
  sendConfig();
}

void handleHapticTest() {
  touch();
  const String ev = server.arg("event");
  JsonDocument doc;
  if (server.hasArg("plain") && !deserializeJson(doc, server.arg("plain")) && doc["seq"].is<JsonArray>()) {
    HapticPattern p;
    int n = 0;
    for (JsonVariant x : doc["seq"].as<JsonArray>()) {
      const int v = x.as<int>();
      if (n < 8 && v > 0 && v <= 255) p.seq[n++] = static_cast<uint8_t>(v);
    }
    device::playPattern(p);
    return server.send(204);
  }
  for (int e = 0; e < kHapticEventCount; ++e) {
    if (ev == hapticKey(static_cast<HapticEvent>(e))) {
      device::playPattern(device::config().haptic[e]);
      return server.send(204);
    }
  }
  sendError(400, "unknown event");
}

void handleNetPost() {
  touch();
  JsonDocument doc;
  if (!parseBody(doc)) return sendError(400, "bad json");
  NetConfig& n = device::netConfig();
  store::netFromJson(doc.as<JsonObjectConst>(), n);
  store::saveNet(n);
  server.send(200, "application/json", "{\"reboot\":true}");
  device::requestReboot(800);
}

void startServices() {
  if (servicesStarted) return;
  servicesStarted = true;

  ArduinoOTA.setHostname(cfg.hostname);
  if (cfg.otaPass[0]) ArduinoOTA.setPassword(cfg.otaPass);
  ArduinoOTA.onStart([] {
    otaActive = true;
    if (otaCb) otaCb(0);
  });
  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    if (otaCb && total) otaCb(static_cast<int>(done * 100ULL / total));
  });
  ArduinoOTA.onEnd([] {
    otaActive = false;
    if (otaCb) otaCb(100);
  });
  ArduinoOTA.onError([](ota_error_t) {
    otaActive = false;
    if (otaCb) otaCb(-1);
  });
  ArduinoOTA.begin();  // also starts mDNS as <hostname>.local
  MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, [] {
    touch();
    server.send_P(200, "text/html; charset=utf-8", kWebPage);
  });
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/config", HTTP_GET, [] { touch(); sendConfig(); });
  server.on("/api/config", HTTP_POST, handleConfigPost);
  server.on("/api/calibrate", HTTP_POST, handleCalibrate);
  server.on("/api/haptic", HTTP_POST, handleHapticTest);
  server.on("/api/net", HTTP_POST, handleNetPost);
  server.on("/api/reboot", HTTP_POST, [] {
    server.send(204);
    device::requestReboot(500);
  });
  server.on("/api/factory-reset", HTTP_POST, [] {
    store::clearAll();
    server.send(204);
    device::requestReboot(500);
  });
  server.onNotFound([] { server.send(404, "text/plain", "not found"); });
  updater.setup(&server, "/update", "admin", cfg.otaPass);
  server.begin();
}

void startAp() {
  if (apOn) return;
  const uint64_t mac = ESP.getEfuseMac();  // bytes are stored little-endian: byte 5 is the last
  snprintf(apSsid, sizeof apSsid, "CubeTimer-%02X%02X", static_cast<unsigned>((mac >> 32) & 0xFF),
           static_cast<unsigned>((mac >> 40) & 0xFF));
  WiFi.mode(cfg.ssid[0] ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(apSsid, strlen(cfg.apPass) >= 8 ? cfg.apPass : nullptr);
  apOn = true;
  Serial.printf("[net] access point %s, http://%s\n", apSsid, WiFi.softAPIP().toString().c_str());
}

}  // namespace

void begin(const NetConfig& c, OtaProgressFn onOta) {
  cfg = c;
  otaCb = onOta;
  WiFi.setHostname(cfg.hostname);
  if (cfg.ssid[0]) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(cfg.ssid, cfg.pass);
    staStartMs = millis();
  } else {
    startAp();
  }
  wifiOn = true;
  lastRequestMs = millis();
  startServices();
}

void loop(uint32_t nowMs, uint16_t idleOffMin) {
  if (!wifiOn) return;

  const bool sta = WiFi.status() == WL_CONNECTED;
  if (cfg.ssid[0] && !sta && !apOn && nowMs - staStartMs > kStaTimeoutMs) startAp();
  // Home Wi-Fi came back: the fallback access point is no longer needed.
  if (sta && apOn && cfg.ssid[0] && WiFi.softAPgetStationNum() == 0) {
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apOn = false;
    Serial.printf("[net] connected to %s, http://%s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  }

  ArduinoOTA.handle();
  server.handleClient();

  if (idleOffMin && !busy() && nowMs - lastRequestMs > idleOffMin * 60000UL) {
    Serial.println("[net] idle, Wi-Fi off");
    shutdown();
  }
}

void shutdown() {
  if (!wifiOn) return;
  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiOn = false;
  apOn = false;
}

WifiState state() {
  if (!wifiOn) return WifiState::Off;
  if (WiFi.status() == WL_CONNECTED) return WifiState::Station;
  if (apOn) return WifiState::AccessPoint;
  return WifiState::Connecting;
}

const char* address() {
  static char buf[16];
  const IPAddress ip = WiFi.status() == WL_CONNECTED ? WiFi.localIP() : WiFi.softAPIP();
  snprintf(buf, sizeof buf, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
  return buf;
}

const char* apName() { return apOn ? apSsid : ""; }

bool busy() { return otaActive || Update.isRunning(); }

bool pagePolledWithin(uint32_t ms) { return lastPollMs && millis() - lastPollMs < ms; }

}  // namespace net
