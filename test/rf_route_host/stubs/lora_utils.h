#pragma once
#include "session.h"
#include "ota_radio_profile.h"
namespace LoRa_Utils {
bool sendOtaFrame(const uint8_t* f,size_t n,bool channelAccess=false);
bool setOtaFastProfile(bool on);
bool otaProfileSupported(const labota::RadioProfile&);
bool configureOtaFastProfile(const labota::RadioProfile&,bool);
uint32_t otaTimeOnAirMs(size_t);
}
