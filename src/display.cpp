#include "display.h"

#include <Arduino_GFX_Library.h>

#include "color_battery.h"
#include "pins.h"

using namespace cube;

namespace {

Arduino_DataBus* bus = nullptr;
Arduino_ST7789* panel = nullptr;
Arduino_Canvas* gfx = nullptr;  // full 240x240 frame buffer, flushed in one go (no flicker)

constexpr int W = 240;
constexpr int H = 240;
constexpr uint16_t BG = 0x0000;
constexpr uint16_t FG = 0xFFFF;
constexpr uint16_t MUTED = 0x8C71;
constexpr uint16_t GHOST_DIV = 7;  // unlit segments are the colour divided by this

uint16_t dim(uint32_t rgb, int div) {
  const uint32_t r = ((rgb >> 16) & 0xFF) / div, g = ((rgb >> 8) & 0xFF) / div, b = (rgb & 0xFF) / div;
  return rgb565((r << 16) | (g << 8) | b);
}

// ---- seven-segment digits ----
const uint8_t kSegments[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

void drawDigit(int x, int y, int w, int h, int t, int d, uint16_t on, uint16_t off) {
  const uint8_t m = (d >= 0 && d <= 9) ? kSegments[d] : 0;
  const int r = t / 2, half = h / 2, g = 2;
  auto seg = [&](int bit, int sx, int sy, int sw, int sh) {
    gfx->fillRoundRect(sx, sy, sw, sh, r, (m >> bit) & 1 ? on : off);
  };
  seg(0, x + t, y, w - 2 * t, t);                                    // a
  seg(1, x + w - t, y + t + g, t, half - t - t / 2 - 2 * g);         // b
  seg(2, x + w - t, y + half + t / 2 + g, t, half - t - t / 2 - 2 * g);  // c
  seg(3, x + t, y + h - t, w - 2 * t, t);                            // d
  seg(4, x, y + half + t / 2 + g, t, half - t - t / 2 - 2 * g);      // e
  seg(5, x, y + t + g, t, half - t - t / 2 - 2 * g);                 // f
  seg(6, x + t, y + half - t / 2, w - 2 * t, t);                     // g
}

// Draws "12:34" style text centred horizontally; only digits and ':'.
void drawTime(const char* s, int y, int maxW, int maxH, uint16_t on, uint16_t off, bool colonOn) {
  int digits = 0, colons = 0;
  for (const char* p = s; *p; ++p) (*p == ':') ? ++colons : ++digits;
  // Glyph width w, thickness t = w/4.5, gap = t*0.7, colon width = t*1.6
  float w = maxW / (digits + colons * 0.36f / 1.0f + (digits + colons - 1) * 0.16f);
  if (w * 1.85f > maxH) w = maxH / 1.85f;
  const int gw = static_cast<int>(w);
  const int gh = static_cast<int>(w * 1.85f);
  const int t = gw * 2 / 9 < 3 ? 3 : gw * 2 / 9;
  const int gap = static_cast<int>(w * 0.16f);
  const int cw = static_cast<int>(w * 0.36f);
  const int total = digits * gw + colons * cw + (digits + colons - 1) * gap;
  int x = (W - total) / 2;
  for (const char* p = s; *p; ++p) {
    if (*p == ':') {
      const uint16_t c = colonOn ? on : off;
      const int dx = x + (cw - t) / 2;
      gfx->fillRoundRect(dx, y + gh / 3 - t / 2, t, t, t / 3, c);
      gfx->fillRoundRect(dx, y + gh * 2 / 3 - t / 2, t, t, t / 3, c);
      x += cw + gap;
    } else {
      drawDigit(x, y, gw, gh, t, *p - '0', on, off);
      x += gw + gap;
    }
  }
}

void formatTime(uint32_t ms, bool roundUp, char* out, size_t n) {
  uint32_t sec = roundUp ? (ms + 999) / 1000 : ms / 1000;
  const uint32_t h = sec / 3600, m = (sec / 60) % 60, s = sec % 60;
  if (h > 0) snprintf(out, n, "%lu:%02lu:%02lu", (unsigned long)h, (unsigned long)m, (unsigned long)s);
  else snprintf(out, n, "%lu:%02lu", (unsigned long)m, (unsigned long)s);
}

void drawBattery(int pct, bool low, int x, int y) {
  const uint16_t c = low ? rgb565(0xFF1744) : (pct > 50 ? rgb565(0x00E676) : rgb565(0xFFC400));
  gfx->drawRoundRect(x, y, 30, 15, 3, FG);
  gfx->fillRect(x + 30, y + 4, 3, 7, FG);
  const int fill = (26 * (pct < 0 ? 0 : pct > 100 ? 100 : pct)) / 100;
  if (fill > 0) gfx->fillRect(x + 2, y + 2, fill, 11, c);
  char buf[6];
  snprintf(buf, sizeof buf, "%d%%", pct);
  gfx->setTextSize(2);
  gfx->setTextColor(low ? c : FG);
  int16_t bx, by;
  uint16_t bw, bh;
  gfx->getTextBounds(buf, 0, 0, &bx, &by, &bw, &bh);
  gfx->setCursor(x - 6 - bw, y);
  gfx->print(buf);
}

void drawWifi(WifiState st, int x, int y) {
  uint16_t c;
  switch (st) {
    case WifiState::Station: c = rgb565(0x00E676); break;
    case WifiState::AccessPoint: c = rgb565(0x40C4FF); break;
    case WifiState::Connecting: c = rgb565(0xFFC400); break;
    default: return;
  }
  // three arcs approximated by stacked bars
  gfx->fillRect(x, y + 10, 3, 4, c);
  gfx->fillRect(x + 4, y + 6, 3, 8, c);
  gfx->fillRect(x + 8, y + 2, 3, 12, c);
}

void label(const char* s, int x, int y, uint8_t size, uint16_t color) {
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  gfx->setCursor(x, y);
  gfx->print(s);
}

void centered(const char* s, int y, uint8_t size, uint16_t color) {
  gfx->setTextSize(size);
  int16_t bx, by;
  uint16_t bw, bh;
  gfx->getTextBounds(s, 0, 0, &bx, &by, &bw, &bh);
  gfx->setTextColor(color);
  gfx->setCursor((W - bw) / 2, y);
  gfx->print(s);
}

void timerLabel(uint32_t sec, char* out, size_t n) {
  if (sec % 60 == 0) snprintf(out, n, "TIMER %lum", (unsigned long)(sec / 60));
  else if (sec < 60) snprintf(out, n, "TIMER %lus", (unsigned long)sec);
  else snprintf(out, n, "TIMER %lu:%02lu", (unsigned long)(sec / 60), (unsigned long)(sec % 60));
}

}  // namespace

bool Display::begin() {
  ledcAttach(pins::LCD_BL, 20000, 8);
  ledcWrite(pins::LCD_BL, 0);
  bus = new Arduino_ESP32SPI(pins::LCD_DC, pins::LCD_CS, pins::LCD_SCLK, pins::LCD_MOSI, GFX_NOT_DEFINED);
  // 240x240 panel on the 240x320 ST7789 RAM: rows are offset by 80 in rotations 2 and 3.
  panel = new Arduino_ST7789(bus, pins::LCD_RST, 0, true, W, H, 0, 0, 0, 80);
  gfx = new Arduino_Canvas(W, H, panel);
  if (!gfx->begin(40000000)) return false;
  gfx->fillScreen(BG);
  gfx->flush();
  return true;
}

void Display::setBrightness(uint8_t percent) {
  if (percent > 100) percent = 100;
  ledcWrite(pins::LCD_BL, static_cast<uint32_t>(percent) * 255 / 100);
}

void Display::render(const Screen& s, uint32_t nowMs) {
  if (s.view.rotation != rotation_) {
    rotation_ = s.view.rotation;
    panel->setRotation(rotation_);
  }
  gfx->fillScreen(BG);
  const View& v = s.view;
  const uint16_t color = rgb565(v.color);
  const uint16_t ghost = dim(v.color, GHOST_DIV);

  // Top bar: mode, Wi-Fi, battery.
  char title[20] = "";
  switch (v.role) {
    case Role::Stopwatch: strcpy(title, "STOPWATCH"); break;
    case Role::Standby: strcpy(title, s.standbyHeld ? "STANDBY*" : "STANDBY"); break;
    case Role::None: strcpy(title, "---"); break;
    default:
      if (s.cfg) timerLabel(s.cfg->timerSec[timerIndex(v.role)], title, sizeof title);
      break;
  }
  label(title, 8, 10, 2, FG);
  drawWifi(s.wifi, 122, 9);
  drawBattery(s.battPct, s.battLow, 200, 10);
  gfx->drawFastHLine(0, 34, W, rgb565(0x303840));

  char buf[16];
  if (v.role == Role::Stopwatch) {
    formatTime(v.timeMs, false, buf, sizeof buf);
    const bool colon = !v.running || (nowMs % 1000) < 500;
    drawTime(buf, 70, 224, 100, color, ghost, colon);
    // tenths
    char t[4];
    snprintf(t, sizeof t, ".%lu", (unsigned long)((v.timeMs / 100) % 10));
    label(t, 196, 178, 2, color);
    if (v.running) {
      gfx->fillTriangle(20, 196, 20, 222, 42, 209, color);
      label("RUN", 50, 202, 2, color);
    } else {
      gfx->fillRect(20, 197, 7, 24, color);
      gfx->fillRect(32, 197, 7, 24, color);
      label("PAUSE", 50, 202, 2, color);
    }
    label("tilt: start/stop", 124, 200, 1, MUTED);
    label("lift: reset", 124, 214, 1, MUTED);
  } else if (isTimer(v.role)) {
    formatTime(v.timeMs, true, buf, sizeof buf);
    drawTime(buf, 66, 224, 110, color, ghost, true);
    // progress bar: remaining part in the current colour
    const int bx = 16, by = 200, bw = W - 32, bh = 16;
    gfx->fillRoundRect(bx, by, bw, bh, bh / 2, rgb565(0x202830));
    const int fw = static_cast<int>((1.0f - v.progress) * bw);
    if (fw > bh) gfx->fillRoundRect(bx, by, fw, bh, bh / 2, color);
  } else if (v.role == Role::Standby) {
    centered("Zz", 90, 6, MUTED);
    centered(s.standbyHeld ? "web page open" : "going to sleep", 180, 2, MUTED);
  } else {
    centered("?", 70, 8, MUTED);
    snprintf(buf, sizeof buf, "axis %s", cube::axisName(s.liveAxis));
    centered(buf, 160, 2, MUTED);
    centered("put the cube on a face", 190, 1, MUTED);
  }
  gfx->flush();
}

void Display::message(const char* title, const char* line, uint32_t color, int progress) {
  if (rotation_ == 255) rotation_ = 0;
  gfx->fillScreen(BG);
  centered(title, 80, 3, rgb565(color));
  if (line) centered(line, 130, 2, FG);
  if (progress >= 0) {
    gfx->drawRoundRect(20, 170, 200, 18, 9, FG);
    const int fw = 196 * (progress > 100 ? 100 : progress) / 100;
    if (fw > 0) gfx->fillRoundRect(22, 172, fw, 14, 7, rgb565(color));
  }
  gfx->flush();
}

void Display::sleep() {
  ledcWrite(pins::LCD_BL, 0);
  if (panel) panel->displayOff();
}
