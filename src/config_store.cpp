#include "config_store.h"

#include <Preferences.h>

using namespace cube;

namespace store {
namespace {

constexpr const char* kNs = "cube";

template <class T>
T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

void colorTo(JsonObject o, const char* key, uint32_t c) {
  char buf[8];
  snprintf(buf, sizeof buf, "#%06lX", static_cast<unsigned long>(c & 0xFFFFFF));
  o[key] = buf;
}

void colorFrom(JsonObjectConst o, const char* key, uint32_t& c) {
  const char* s = o[key] | static_cast<const char*>(nullptr);
  if (!s) return;
  if (*s == '#') ++s;
  if (strlen(s) != 6) return;
  char* end = nullptr;
  const unsigned long v = strtoul(s, &end, 16);
  if (end && *end == 0) c = static_cast<uint32_t>(v);
}

template <class T>
void num(JsonObjectConst o, const char* key, T& v, T lo, T hi) {
  JsonVariantConst x = o[key];
  if (x.is<float>() || x.is<int>() || x.is<long>()) v = clampv(static_cast<T>(x.as<float>()), lo, hi);
}

void copyStr(char* dst, size_t n, const char* src) {
  strncpy(dst, src ? src : "", n - 1);
  dst[n - 1] = 0;
}

}  // namespace

void toJson(const Config& c, JsonObject out) {
  JsonObject faces = out["faces"].to<JsonObject>();
  for (int r = 0; r < kRoleCount; ++r) {
    JsonObject f = faces[roleKey(static_cast<Role>(r))].to<JsonObject>();
    f["axis"] = c.faceAxis[r];
    f["rot"] = c.faceRotation[r];
  }
  JsonArray timers = out["timers"].to<JsonArray>();
  for (int i = 0; i < kTimerCount; ++i) timers.add(c.timerSec[i]);

  JsonObject d = out["detect"].to<JsonObject>();
  d["maxAngle"] = c.faceMaxAngleDeg;
  d["stableMs"] = c.faceStableMs;
  d["standbyMs"] = c.standbyDelayMs;

  JsonObject g = out["gesture"].to<JsonObject>();
  g["tiltStart"] = c.tiltStartDeg;
  g["jerkStart"] = c.jerkStartG;
  g["tiltRest"] = c.tiltRestDeg;
  g["tiltToggle"] = c.tiltToggleDeg;
  g["lift"] = c.liftThresholdG;
  g["settleMs"] = c.settleMs;
  g["timeoutMs"] = c.gestureTimeoutMs;
  g["resetKeepsRunning"] = c.resetKeepsRunning;

  JsonObject h = out["haptic"].to<JsonObject>();
  for (int e = 0; e < kHapticEventCount; ++e) {
    JsonArray a = h[hapticKey(static_cast<HapticEvent>(e))].to<JsonArray>();
    for (int i = 0; i < 8 && c.haptic[e].seq[i]; ++i) a.add(c.haptic[e].seq[i]);
  }

  JsonObject disp = out["display"].to<JsonObject>();
  colorTo(disp, "timerStart", c.colorTimerStart);
  colorTo(disp, "timerEnd", c.colorTimerEnd);
  colorTo(disp, "stopwatch", c.colorStopwatch);
  colorTo(disp, "paused", c.colorPaused);
  disp["brightness"] = c.brightness;

  JsonObject p = out["power"].to<JsonObject>();
  p["battCal"] = c.battCalibration;
  p["lowV"] = c.lowBattV;
  p["cutoffV"] = c.cutoffV;
  p["wakeMg"] = c.wakeThresholdMg;
  p["idleSleepMin"] = c.idleSleepMin;
  p["wifiIdleOffMin"] = c.wifiIdleOffMin;
}

void fromJson(JsonObjectConst in, Config& c) {
  JsonObjectConst faces = in["faces"];
  if (!faces.isNull()) {
    for (int r = 0; r < kRoleCount; ++r) {
      JsonObjectConst f = faces[roleKey(static_cast<Role>(r))];
      if (f.isNull()) continue;
      num<int8_t>(f, "axis", c.faceAxis[r], 0, 5);
      num<uint8_t>(f, "rot", c.faceRotation[r], 0, 3);
    }
  }
  JsonArrayConst timers = in["timers"];
  for (int i = 0; i < kTimerCount && i < static_cast<int>(timers.size()); ++i) {
    c.timerSec[i] = clampv<uint32_t>(timers[i].as<uint32_t>(), 1, 24 * 3600);
  }

  JsonObjectConst d = in["detect"];
  if (!d.isNull()) {
    num<float>(d, "maxAngle", c.faceMaxAngleDeg, 10, 44);
    num<uint16_t>(d, "stableMs", c.faceStableMs, 50, 5000);
    num<uint16_t>(d, "standbyMs", c.standbyDelayMs, 200, 60000);
  }

  JsonObjectConst g = in["gesture"];
  if (!g.isNull()) {
    num<float>(g, "tiltStart", c.tiltStartDeg, 2, 60);
    num<float>(g, "jerkStart", c.jerkStartG, 0.05f, 2);
    num<float>(g, "tiltRest", c.tiltRestDeg, 1, 30);
    num<float>(g, "tiltToggle", c.tiltToggleDeg, 3, 80);
    num<float>(g, "lift", c.liftThresholdG, 0.1f, 3);
    num<uint16_t>(g, "settleMs", c.settleMs, 50, 5000);
    num<uint16_t>(g, "timeoutMs", c.gestureTimeoutMs, 500, 30000);
    if (g["resetKeepsRunning"].is<bool>()) c.resetKeepsRunning = g["resetKeepsRunning"];
  }

  JsonObjectConst h = in["haptic"];
  if (!h.isNull()) {
    for (int e = 0; e < kHapticEventCount; ++e) {
      JsonArrayConst a = h[hapticKey(static_cast<HapticEvent>(e))];
      if (a.isNull()) continue;
      HapticPattern p;
      int n = 0;
      for (JsonVariantConst x : a) {
        if (n >= 8) break;
        const int val = x.as<int>();
        if (val <= 0 || val > 255 || (val > 123 && val < 128)) continue;
        p.seq[n++] = static_cast<uint8_t>(val);
      }
      c.haptic[e] = p;
    }
  }

  JsonObjectConst disp = in["display"];
  if (!disp.isNull()) {
    colorFrom(disp, "timerStart", c.colorTimerStart);
    colorFrom(disp, "timerEnd", c.colorTimerEnd);
    colorFrom(disp, "stopwatch", c.colorStopwatch);
    colorFrom(disp, "paused", c.colorPaused);
    num<uint8_t>(disp, "brightness", c.brightness, 5, 100);
  }

  JsonObjectConst p = in["power"];
  if (!p.isNull()) {
    num<float>(p, "battCal", c.battCalibration, 0.8f, 1.2f);
    num<float>(p, "lowV", c.lowBattV, 3.0f, 4.0f);
    num<float>(p, "cutoffV", c.cutoffV, 3.0f, 3.8f);
    num<uint16_t>(p, "wakeMg", c.wakeThresholdMg, 16, 2000);
    num<uint16_t>(p, "idleSleepMin", c.idleSleepMin, 0, 1440);
    num<uint16_t>(p, "wifiIdleOffMin", c.wifiIdleOffMin, 0, 1440);
  }
}

void netToJson(const NetConfig& n, JsonObject out) {
  out["ssid"] = n.ssid;
  out["hasPass"] = n.pass[0] != 0;
  out["hostname"] = n.hostname;
}

void netFromJson(JsonObjectConst in, NetConfig& n) {
  if (in["ssid"].is<const char*>()) copyStr(n.ssid, sizeof n.ssid, in["ssid"]);
  const char* pass = in["pass"] | "";
  if (*pass) copyStr(n.pass, sizeof n.pass, pass);
  if (in["clearPass"] == true) n.pass[0] = 0;
  const char* host = in["hostname"] | "";
  if (*host) copyStr(n.hostname, sizeof n.hostname, host);
  const char* ap = in["apPass"] | "";
  if (strlen(ap) >= 8) copyStr(n.apPass, sizeof n.apPass, ap);
  const char* ota = in["otaPass"] | "";
  if (*ota) copyStr(n.otaPass, sizeof n.otaPass, ota);
}

void load(Config& cfg, NetConfig& net) {
  Preferences prefs;
  if (!prefs.begin(kNs, true)) return;  // first boot: namespace does not exist yet
  const String json = prefs.getString("cfg", "");
  if (json.length()) {
    JsonDocument doc;
    if (!deserializeJson(doc, json)) fromJson(doc.as<JsonObjectConst>(), cfg);
  }
  copyStr(net.ssid, sizeof net.ssid, prefs.getString("ssid", net.ssid).c_str());
  copyStr(net.pass, sizeof net.pass, prefs.getString("pass", net.pass).c_str());
  copyStr(net.hostname, sizeof net.hostname, prefs.getString("host", net.hostname).c_str());
  copyStr(net.apPass, sizeof net.apPass, prefs.getString("appass", net.apPass).c_str());
  copyStr(net.otaPass, sizeof net.otaPass, prefs.getString("otapass", net.otaPass).c_str());
  prefs.end();
}

void save(const Config& cfg) {
  JsonDocument doc;
  toJson(cfg, doc.to<JsonObject>());
  String json;
  serializeJson(doc, json);
  Preferences prefs;
  prefs.begin(kNs, false);
  prefs.putString("cfg", json);
  prefs.end();
}

void saveNet(const NetConfig& n) {
  Preferences prefs;
  prefs.begin(kNs, false);
  prefs.putString("ssid", n.ssid);
  prefs.putString("pass", n.pass);
  prefs.putString("host", n.hostname);
  prefs.putString("appass", n.apPass);
  prefs.putString("otapass", n.otaPass);
  prefs.end();
}

void clearAll() {
  Preferences prefs;
  prefs.begin(kNs, false);
  prefs.clear();
  prefs.end();
}

}  // namespace store
