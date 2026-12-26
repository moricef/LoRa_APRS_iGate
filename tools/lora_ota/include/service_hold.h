#pragma once
#include <cstdint>
namespace labota {
// Keeps a station's own APRS frames off the channel while the relays of a route
// repeat its last OTA answer. That answer closes the session, so an overdue
// beacon would otherwise go out at once, on top of the first relay.
// Reception goes on; the held frames are sent when the hold ends.
class ServiceHold {
    uint32_t since=0,length=0;
public:
    static constexpr uint32_t RELAYS=3; // longest wait: the relays of a chain in turn
    static uint32_t duration(uint32_t answerAirMs) {return RELAYS*(answerAirMs+1000U);}
    void start(uint32_t now,uint32_t ms) {since=now;length=ms;}
    bool active(uint32_t now) {
        if(length && uint32_t(now-since)>=length)length=0;
        return length!=0;
    }
};
}
