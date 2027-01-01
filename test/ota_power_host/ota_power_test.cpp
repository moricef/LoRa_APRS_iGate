#include <cassert>
#include <cstdio>
#include "ota_power.h"

int main() {
    // T-Beam 1W configured at 0 dBm, profile at 20 dBm.
    assert(OTA_POWER::applied(20, 0, true) == 0);
    assert(OTA_POWER::applied(20, 18, true) == 18);
    assert(OTA_POWER::applied(2, 18, true) == 2);
    // Boards without amplifier use the requested power.
    assert(OTA_POWER::applied(20, 2, false) == 20);
    assert(OTA_POWER::applied(2, 20, false) == 2);
    puts("ota power: ok");
}
