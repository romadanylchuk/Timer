#pragma once
// State owned by main.cpp that the web server reads and changes.

#include "app.h"
#include "config.h"

namespace device {

cube::App& app();
const cube::Config& config();
cube::NetConfig& netConfig();
void applyConfig(const cube::Config& cfg);  // validate, save to NVS, use immediately
float batteryVolts();
int batteryPercent();
cube::Vec3 lastAccel();
bool imuOk();
bool hapticsOk();
const char* wakeReason();
uint16_t imuRecoveryCount();
void playPattern(const cube::HapticPattern& p);
void requestReboot(uint32_t delayMs);

}  // namespace device
