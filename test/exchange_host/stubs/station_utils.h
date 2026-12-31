#pragma once
#include <Arduino.h>
struct LastHeardStation { String station; };
namespace STATION_Utils {
    inline bool isManager(const String&) { return false; }
    inline String localReplyHeader(const String& local, const String&, bool) { return local + ">APLRG1,RELAY"; }
}
