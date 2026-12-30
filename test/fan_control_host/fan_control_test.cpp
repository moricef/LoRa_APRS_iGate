#include <assert.h>
#include <stdio.h>
#include "fan_control.h"

int main() {
    // Probe formula: 25 C at half the supply, warmer when the voltage rises.
    assert(fabsf(FanControl::celsius(1650) - 25.0f) < 0.1f);
    assert(FanControl::celsius(2400) > 50.0f && FanControl::celsius(900) < 10.0f);
    assert(isnan(FanControl::celsius(0)) && isnan(FanControl::celsius(3300)));

    {   // At rest the fan is off; a transmission keeps it on for 30 s.
        FanControl f; f.reading(25, 1000);
        assert(!f.fanNeeded(1000));
        f.transmitted(3000, 5000);
        assert(f.fanNeeded(34999) && !f.fanNeeded(35000));
    }
    {   // Temperature thresholds and their hysteresis.
        FanControl f;
        f.reading(49, 0);      assert(!f.fanNeeded(0));
        f.reading(50, 30000);  assert(f.fanNeeded(30000));
        f.reading(43, 60000);  assert(f.fanNeeded(60000));
        f.reading(41, 90000);  assert(!f.fanNeeded(90000));
        f.reading(85, 120000); assert(f.txBlocked());
        f.reading(76, 150000); assert(f.txBlocked() && f.fanNeeded(150000));
        f.reading(74, 180000); assert(!f.txBlocked() && f.fanNeeded(180000));
    }
    {   // No reading ever: the fan follows the air time, at most ten minutes.
        FanControl f; f.reading(NAN, 0);
        assert(!f.fanNeeded(0));
        f.transmitted(6000, 1000);
        assert(f.fanNeeded(60999) && !f.fanNeeded(61000));
        uint32_t now = 100000;
        for (int i = 0; i < 500; i++) { now += 1000; f.transmitted(1000, now); }
        assert(f.fanNeeded(now + 599999) && !f.fanNeeded(now + 600000));
    }
    {   // The probe stops answering while hot: cool for ten minutes, do not stay blocked.
        FanControl f; f.reading(90, 0);
        assert(f.txBlocked() && f.fanNeeded(120000));
        assert(f.fanNeeded(120001) && !f.txBlocked() && !f.probeValid(120001));
        assert(f.fanNeeded(720000) && !f.fanNeeded(720001));
    }
    {   // The millisecond counter wraps after 49 days.
        FanControl f; const uint32_t end = 0xffffff00u;
        f.reading(25, end); f.transmitted(1000, end);
        assert(f.fanNeeded(end + 29999) && !f.fanNeeded(end + 30000) && f.probeValid(end + 30000));
    }
    puts("fan_control: OK");
}
