#pragma once
#include <cstdint>

namespace labota {
// Rollback of an application started by radio and not confirmed. The time
// allowed runs from the boot. Through several relays one exchange takes almost
// a minute: as long as the controller is heard, it gets more time, up to a
// limit that no traffic can extend.
struct ConfirmWindow {
    static constexpr uint32_t FIRST_MS=180000, HEARD_MS=120000, LIMIT_MS=480000;
    uint32_t bootAt=0,deadline=FIRST_MS; // deadline counted from bootAt

    void begin(uint32_t now) {bootAt=now;deadline=FIRST_MS;}
    // An authenticated order of this station's controller.
    void heard(uint32_t now) {
        uint32_t next=uint32_t(now-bootAt)+HEARD_MS;
        if(next>LIMIT_MS)next=LIMIT_MS;
        if(next>deadline)deadline=next;
    }
    bool expired(uint32_t now) const {return uint32_t(now-bootAt)>deadline;}
};
}
