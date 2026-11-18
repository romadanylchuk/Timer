#pragma once
// Wi-Fi (station with access-point fallback), web UI + JSON API, OTA (espota and /update).

#include <cstdint>

#include "config.h"
#include "display.h"

namespace net {

using OtaProgressFn = void (*)(int percent);  // -1 = finished or failed

void begin(const cube::NetConfig& cfg, OtaProgressFn onOta);
void loop(uint32_t nowMs, uint16_t idleOffMin);
void shutdown();

WifiState state();
const char* address();  // IP as text for the current network (station or access point)
const char* apName();   // "CubeTimer-XXXX" while the access point is up, else ""
bool busy();                          // firmware update in progress
bool pagePolledWithin(uint32_t ms);   // a browser has the settings page open

}  // namespace net
