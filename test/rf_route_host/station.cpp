// One simulated station around the production src/rf_route.cpp. The Makefile
// compiles it once per station with its own names for the firmware modules.
#include "../../src/rf_route.cpp"
#include "stations.h"
#define CAT(a,b) a##b
#define NAME(a,b) CAT(a,b)
Configuration Config;
static Station me;
bool LoRa_Utils::sendOtaFrame(const uint8_t* f,size_t n,bool) {
    uint8_t routed[255];
    if(RF_ROUTE::routedReply()) {n=RF_ROUTE::wrapReply(f,n,routed);if(!n)return false;f=routed;} // as lora_utils.cpp
    me.sent.push_back({std::vector<uint8_t>(f,f+n),me.fast});return true;
}
bool LoRa_Utils::setOtaFastProfile(bool on) {me.fast=on;return true;}
bool LoRa_Utils::otaProfileSupported(const labota::RadioProfile&) {return true;}
bool LoRa_Utils::configureOtaFastProfile(const labota::RadioProfile&,bool) {return true;}
uint32_t LoRa_Utils::otaTimeOnAirMs(size_t) {return 100;}
bool RF_OTA::busy() {return false;}
// Answers every order with a bare signed-looking ACK; the real session code is not under test.
bool RF_OTA::handle(const uint8_t* f,size_t n) {
    me.orders.emplace_back(f,f+n);
    std::vector<uint8_t> r(f,f+35);r[4]=128;r[17]=0;r[18]=6;
    memcpy(&r[19],f+27,8);memcpy(&r[27],f+19,8);
    r.push_back(f[4]);r.insert(r.end(),5,0);r.insert(r.end(),16,0);
    return LoRa_Utils::sendOtaFrame(r.data(),r.size());
}
Station* NAME(station_,STATION)() {
    me.receive=[](const uint8_t* f,size_t n) {RF_ROUTE::handle(f,n);};
    me.tick=RF_ROUTE::tick;me.busy=RF_ROUTE::busy;me.serves=RF_ROUTE::servesTarget;
    me.keep=RF_ROUTE::keepServing;me.end=RF_ROUTE::endServing;me.upstream=RF_ROUTE::sendUpstream;
    me.behind=RF_ROUTE::behindRelays;
    me.relay=[](const char* self,const char* target,const char* before,const char* after) {
        Config.callsign=self;RF_ROUTE::replaceNetworkKey("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
        return RF_ROUTE::setRadioRelay("CTRL",target,before,after);
    };
    me.target=[](const char* self,const char* via) {
        Config.callsign=self;RF_ROUTE::replaceNetworkKey("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA");
        return RF_ROUTE::setRadioTarget("CTRL",via);
    };
    me.off=[](bool fails) {Preferences::clearFails=fails;auto e=RF_ROUTE::clearRadioRoute();Preferences::clearFails=false;return e;};
    me.describe=RF_ROUTE::describeRoute;
    me.send=[](const uint8_t* f,size_t n) {LoRa_Utils::sendOtaFrame(f,n);};
    return &me;
}
