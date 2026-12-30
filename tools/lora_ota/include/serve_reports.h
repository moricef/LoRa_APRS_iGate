#pragma once
#include "serve_engine.h"

namespace labota {
// Probe via GET_STATUS. Old firmware echoes the offset but never reports
// this out-of-range value as its written byte count.
constexpr uint32_t SERVE_REPORTS_V1=0x53525601;
// Same probe: this station can serve the target it relays the orders of.
constexpr uint32_t SERVE_RELAY_V1=0x53525602;

struct ServeReports {
    static constexpr uint32_t INTERVAL_MS=60000, REPEAT_MS=1500;
    uint32_t last=0,position=0,sequence=0;
    bool enabled=false,repeat=false;

    void begin(bool requested,uint32_t now,uint32_t start) {
        enabled=requested;last=now;position=start;sequence=0;repeat=false;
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
    void sentFinal(uint32_t now) {
        if(repeat)enabled=false;
        repeat=enabled;last=now;
    }
    bool terminalDue(uint32_t now) const {
        return enabled && (!repeat || uint32_t(now-last)>=REPEAT_MS);
    }
};
}
