#include "service_hold.h"
#include <cstdio>
#include <cstdlib>
#define CHECK(x) do {if(!(x)) {std::printf("line %d: %s\n",__LINE__,#x);std::exit(1);}} while(0)
using labota::ServiceHold;
int main() {
    ServiceHold h;
    CHECK(!h.active(0) && !h.active(123456));
    // SF12/125 kHz: a 162-byte answer lasts about 6 s, so two relays need 12 s.
    const uint32_t ms=ServiceHold::duration(6000);
    CHECK(ms>=18000 && ms<=30000);
    h.start(1000,ms);
    CHECK(h.active(1000) && h.active(1010) && h.active(1000+ms-1));
    CHECK(!h.active(1000+ms));
    CHECK(!h.active(1010)); // once over, it does not come back when millis() wraps
    h.start(0xFFFFFF00U,ms); // across the millis() wrap
    CHECK(h.active(0xFFFFFF01U) && h.active(5000) && !h.active(ms));
    std::puts("service hold ok");
}
