#pragma once

#include <Arduino.h>

namespace DIGI_Utils {
String generateDigipeatedPacket(const String& packet, bool thirdParty, bool headerOnly = false);
void processLoRaPacket(const String& packet);
}
