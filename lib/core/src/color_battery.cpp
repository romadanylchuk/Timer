#include "color_battery.h"

#include <cmath>

namespace cube {
namespace {

struct Hsv { float h, s, v; };

Hsv toHsv(uint32_t c) {
  const float r = ((c >> 16) & 0xFF) / 255.0f, g = ((c >> 8) & 0xFF) / 255.0f, b = (c & 0xFF) / 255.0f;
  const float mx = std::fmax(r, std::fmax(g, b)), mn = std::fmin(r, std::fmin(g, b));
  const float d = mx - mn;
  float h = 0;
  if (d > 0) {
    if (mx == r) h = 60 * std::fmod((g - b) / d, 6.0f);
    else if (mx == g) h = 60 * ((b - r) / d + 2);
    else h = 60 * ((r - g) / d + 4);
  }
  if (h < 0) h += 360;
  return {h, mx > 0 ? d / mx : 0, mx};
}

uint32_t fromHsv(Hsv x) {
  const float c = x.v * x.s;
  const float hp = x.h / 60.0f;
  const float xx = c * (1 - std::fabs(std::fmod(hp, 2.0f) - 1));
  float r = 0, g = 0, b = 0;
  if (hp < 1) { r = c; g = xx; }
  else if (hp < 2) { r = xx; g = c; }
  else if (hp < 3) { g = c; b = xx; }
  else if (hp < 4) { g = xx; b = c; }
  else if (hp < 5) { r = xx; b = c; }
  else { r = c; b = xx; }
  const float m = x.v - c;
  auto ch = [m](float v) { return static_cast<uint32_t>(std::lround((v + m) * 255)) & 0xFF; };
  return (ch(r) << 16) | (ch(g) << 8) | ch(b);
}

}  // namespace

uint32_t blendHsv(uint32_t from, uint32_t to, float t) {
  if (t <= 0) return from;
  if (t >= 1) return to;
  Hsv a = toHsv(from), b = toHsv(to);
  float dh = b.h - a.h;  // shortest way around the hue circle
  if (dh > 180) dh -= 360;
  if (dh < -180) dh += 360;
  Hsv m{a.h + dh * t, a.s + (b.s - a.s) * t, a.v + (b.v - a.v) * t};
  if (m.h < 0) m.h += 360;
  if (m.h >= 360) m.h -= 360;
  return fromHsv(m);
}

int batteryPercent(float v) {
  static const float table[][2] = {
      {4.20f, 100}, {4.10f, 90}, {4.00f, 78}, {3.90f, 64}, {3.80f, 47},
      {3.70f, 28},  {3.60f, 14}, {3.50f, 6},  {3.40f, 2},  {3.30f, 0},
  };
  const int n = sizeof(table) / sizeof(table[0]);
  if (v >= table[0][0]) return 100;
  if (v <= table[n - 1][0]) return 0;
  for (int i = 1; i < n; ++i) {
    if (v >= table[i][0]) {
      const float t = (v - table[i][0]) / (table[i - 1][0] - table[i][0]);
      return static_cast<int>(std::lround(table[i][1] + t * (table[i - 1][1] - table[i][1])));
    }
  }
  return 0;
}

}  // namespace cube
