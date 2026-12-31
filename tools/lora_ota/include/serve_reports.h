#pragma once
#include "serve_engine.h"

namespace labota {
// Probe via GET_STATUS. Old firmware echoes the offset but never reports
// this out-of-range value as its written byte count.
constexpr uint32_t SERVE_REPORTS_V1=0x53525601;
// Same probe: this station can serve the target it relays the orders of, take
// its own orders through the same relays and send its reports back that way.
constexpr uint32_t SERVE_RELAY_V1=0x53525602;

struct ServeReports {
    static constexpr uint32_t INTERVAL_MS=60000, REPEAT_MS=1500, RETRY_MS=500, PATIENCE_MS=45000;
    // Behind relays the controller cannot follow on the transfer profile. This
    // station then listens on the normal profile after one report in four.
    static constexpr uint32_t ORDER_EVERY=4, MAX_LISTEN_S=45;
    uint32_t listenMs=0,listenFrom=0;
    bool listening=false;
    uint32_t last=0,position=0,sequence=0;
    bool enabled=false,repeat=false,refused=false;
    uint32_t refusedSince=0,repeatMs=REPEAT_MS;

    void begin(bool requested,uint32_t now,uint32_t start) {
        enabled=requested;last=now;position=start;sequence=0;repeat=refused=false;repeatMs=REPEAT_MS;
        listenMs=0;listening=false;
    }
    // Called once the report with this sequence has been sent.
    bool listen(uint32_t now) {
        if(!listenMs || sequence%ORDER_EVERY)return false;
        listenFrom=now;return listening=true;
    }
    bool listenOver(uint32_t now) {
        if(!listening || uint32_t(now-listenFrom)<listenMs)return false;
        listening=false;last=now;return true;
    }
    // Never leave the transfer profile in a burst, during a repair or
    // while waiting for an answer. Skip the final page: finish comes next.
    bool page(const ServeEngine& s,uint32_t now) {
        if(!enabled || s.state!=ServeEngine::SENDING || s.position==position ||
           s.nextIndex || s.attempt || s.waiting || s.stopping)return false;
        position=s.position;
        if(uint32_t(now-last)<INTERVAL_MS)return false;
        last=now;return true;
    }
    // Two terminal reports cover a lost frame. The interval starts after TX.
    // A report that did not leave (busy channel, radio refusal) is not one.
    void sentFinal(uint32_t now,bool sent=true) {
        if(!sent) {
            if(!refused) {refused=true;refusedSince=now;}
            if(uint32_t(now-refusedSince)>=PATIENCE_MS)enabled=false;
            last=now;return;
        }
        refused=false;
        if(repeat)enabled=false;
        repeat=enabled;last=now;
    }
    bool terminalDue(uint32_t now) const {
        if(refused)return enabled && uint32_t(now-last)>=RETRY_MS;
        return enabled && (!repeat || uint32_t(now-last)>=repeatMs);
    }
};
}
