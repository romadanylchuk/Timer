#pragma once
// Config <-> JSON (web API) and persistence in NVS.

#include <ArduinoJson.h>

#include "config.h"

namespace store {

void load(cube::Config& cfg, cube::NetConfig& net);
void save(const cube::Config& cfg);
void saveNet(const cube::NetConfig& net);
void clearAll();

void toJson(const cube::Config& cfg, JsonObject out);
// Applies only the keys present in `in`; values are clamped to sane ranges.
void fromJson(JsonObjectConst in, cube::Config& cfg);

void netToJson(const cube::NetConfig& net, JsonObject out);  // passwords are not returned
void netFromJson(JsonObjectConst in, cube::NetConfig& net);  // empty password = keep current

}  // namespace store
