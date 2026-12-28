#include "Arduino.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <vector>

static uint32_t nowMs = 0;
static uint32_t testMillis() { return nowMs; }
#define millis testMillis

// Replace hardware dependencies, not the station-routing implementation.
#define BATTERY_UTILS_H_
#define APRS_IS_UTILS_H_
#define CONFIGURATION_H_
#define LORA_UTILS_H_
#define DISPLAY_H_
#define UTILS_H_

struct Configuration {
    String callsign = "N7UV-44", tacticalCallsign = "TSRXBX", blacklist;
    unsigned rememberStationTime = 1;
    struct { String managers; } remoteManagement;
    struct { String regionalAliases = "WIDE"; } digi;
    struct { String path = "WIDE1-1"; } beacon;
    struct { bool txActive = true; } loramodule;
    void writeFile() {}
};
Configuration Config;
String fourthLine;
bool shouldSleepLowVoltage = false;
static unsigned radioTransmissions = 0;
static std::vector<std::string> logs;
namespace LoRa_Utils {
    struct RxtRxContext { bool valid; int rssi; float snr; int fo; int tth; };
    static RxtRxContext captureRxtRxContext() { return {}; }
    static bool isReceiving() { return false; }
    static bool sendNewPacket(const String&, const RxtRxContext*, bool = false) {
        ++radioTransmissions;
        return true;
    }
}
namespace Utils {
    static bool callsignIsValid(const String& name) { return name == "N7UV-4"; }
    static void println(const String& text) { logs.push_back(text.c_str()); }
    static void showActiveStations() {}
}
static void delay(unsigned) {}
static void displayToggle(bool) {}
static struct { void restart() {} } ESP;
static struct { void println(const char*) {} } Serial;

#include "../../src/station_utils.cpp"

int main() {
    const auto receive = [](uint32_t when, const char* packet) {
        nowMs = when;
        STATION_Utils::observeReturnPath(packet);
        assert(outputPacketBuffer.empty());
        assert(radioTransmissions == 0);
    };
    receive(100, "N7UV-4>APLRT1:>one");
    receive(200, "N7UV-4>APLRT1,SOMTNP*:>one");
    assert(lastHeardStations.size() == 1);
    auto& history = lastHeardStations.front().observedPaths;
    assert(history.primary.route.valid && history.primary.route.path.empty());
    assert(history.alternative.route.path == "SOMTNP");
    String selected;
    assert(STATION_Utils::getReturnPath("N7UV-4", selected) && selected == "");
    assert(STATION_Utils::localReplyHeader("TSRXBX", "N7UV-4", false) == "TSRXBX>APLRG1,RFONLY");
    receive(300, "N7UV-4>APLRT1,N7UV-44,OTHER*:>one");
    assert(history.alternative.route.path == "SOMTNP" && history.alternative.lastSeen == 200);
    receive(310, "N7UV-4>APLRT1,n7uv-44*,OTHER*:>one");
    receive(320, "N7UV-4>APLRT1,tsrxbx,OTHER*:>one");
    assert(history.alternative.route.path == "SOMTNP" && history.alternative.lastSeen == 200);
    logs.clear();
    receive(400, "N7UV-4>APLRT1:>one");
    for (const auto& log : logs) assert(log.find("Observed alternative") == std::string::npos);
    receive(500, "N7UV-4>APLRT1,SOMTNP*:>two");
    assert(STATION_Utils::getReturnPath("N7UV-4", selected) && selected == "SOMTNP");
    assert(history.alternative.route.valid && history.alternative.route.path.empty());
    assert(history.alternative.lastSeen == 400);
    // A new packet relayed only by aliases must not replace the known route.
    receive(510, "N7UV-4>APLRT1,WIDE1*,WIDE2*:>three");
    assert(STATION_Utils::getReturnPath("N7UV-4", selected) && selected == "SOMTNP");
    assert(history.primary.route.path == "SOMTNP" && history.alternative.lastSeen == 400);
    // Invalid RF traffic can refresh heard status, not passive route evidence.
    receive(60000, "N7UV-4>APLRT1,BAD,BAD*:>broken");
    logs.clear();
    receive(60001, "N7UV-4>APLRT1,BAD,BAD*:>broken");
    for (const auto& log : logs) assert(log.find("Invalid RF path") == std::string::npos);
    nowMs = 60400;
    STATION_Utils::deleteNotHeard();
    assert(!history.alternative.route.valid && history.primary.route.valid);
    nowMs = 60500;
    STATION_Utils::deleteNotHeard();
    assert(!history.primary.route.valid);
    assert(STATION_Utils::getReturnPath("N7UV-4", selected) && selected == "SOMTNP");
    nowMs = 120001;
    assert(!STATION_Utils::getReturnPath("N7UV-4", selected));
    assert(lastHeardStations.empty());
    assert(!STATION_Utils::getReturnPath("UNKNOWN", selected));
    receive(130000, "N7UV-4>APLRT1,F4MLV-5*:>late");
    receive(130100, "N7UV-4>APLRT1,F4MLV-7*:>late");
    receive(180900, "N7UV-4>APLRT1,N7UV-44,WIDE2*:>late");
    receive(181000, "N7UV-4>APLRT1,tsrxbx,F4MLV-6*:>late");
    assert(STATION_Utils::getReturnPath("N7UV-4", selected) && selected == "F4MLV-5");
    const auto& late = lastHeardStations.front().observedPaths;
    assert(late.primary.lastSeen == 130000 && late.alternative.lastSeen == 130100);
    receive(181100, "N7UV-4>APLRT1,F4MLV-9*:>late");
    assert(STATION_Utils::getReturnPath("N7UV-4", selected) && selected == "F4MLV-9");
    assert(late.alternative.route.path == "F4MLV-5" && late.alternative.lastSeen == 130000);
    assert(outputPacketBuffer.empty() && radioTransmissions == 0);
    static_assert(sizeof(LastHeardObject) < sizeof(LastHeardStation),
                  "objects must not allocate a station route cache");
    assert(STATION_Utils::checkObjectTime("N7UV>APRS:;OBJECT123*111111z"));
    assert(!STATION_Utils::checkObjectTime("N7UV>APRS:;OBJECT123*111111z"));
    std::puts("PASS: actual station reception, reflected frames, quiet logging, selected route, independent expiry, unknown station and no queued/radio transmissions");
}
