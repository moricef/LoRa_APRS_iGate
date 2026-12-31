#pragma once
#include <Arduino.h>
namespace OTA_SIGNING {
enum class Policy { Optional, Required, Unreadable };
enum class Slot { Empty, Installed, Unreadable };
Policy policy();
bool setRequired(bool);
const char* setKey(unsigned, uint8_t, const String&);
bool clearKey(unsigned);
Slot slotState(unsigned);
String fingerprint(unsigned);
uint8_t keyId(unsigned);
}
