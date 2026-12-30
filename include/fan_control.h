/* Copyright (C) 2026 Ricardo Guzman - CA2RXU
 *
 * This file is part of LoRa APRS iGate.
 *
 * LoRa APRS iGate is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * LoRa APRS iGate is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with LoRa APRS iGate. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef FAN_CONTROL_H_
#define FAN_CONTROL_H_

#include <math.h>
#include <stdint.h>

// Decisions for a board with a fan and a temperature probe on its power
// amplifier, without any Arduino dependency (host tested).
// Thresholds and probe formula: CA2RXU firmware, adapted there from KJ7NYE's
// LoRa_FieldOps_APRS_Tracker (GPLv3).
class FanControl {
public:
    static constexpr float      FAN_ON_C        = 50.0f;
    static constexpr float      FAN_OFF_C       = 42.0f;
    static constexpr float      TX_BLOCK_C      = 85.0f;
    static constexpr float      TX_UNBLOCK_C    = 75.0f;
    static constexpr uint32_t   COOLDOWN_MS     = 30000;
    static constexpr uint32_t   PROBE_VALID_MS  = 120000;   // four missed readings
    static constexpr uint32_t   BLIND_FACTOR    = 10;       // without the probe: fan time for each unit of air time
    static constexpr uint32_t   BLIND_MAX_MS    = 600000;

    // Probe between 3.3 V and the pin, 10 kohm from the pin to ground.
    // NAN when the reading failed: the converter is shared with the Wi-Fi.
    static float celsius(uint32_t millivolts) {
        if (millivolts <= 100 || millivolts >= 3300) return NAN;
        const float resistance = 10000.0f * (3300.0f - millivolts) / millivolts;
        return 1.0f / (1.0f / 298.15f + logf(resistance / 10000.0f) / 3380.0f) - 273.15f;
    }

    void reading(float temperature, uint32_t now) {
        if (isnan(temperature)) return;
        lastC       = temperature;
        lastRead    = now;
        measured    = true;
        if (temperature >= TX_BLOCK_C) blocked = true;
        else if (temperature < TX_UNBLOCK_C) blocked = false;
        if (temperature >= FAN_ON_C) hot = true;
        else if (temperature < FAN_OFF_C) hot = false;
    }

    void transmitted(uint32_t airMs, uint32_t now) {
        uint32_t remaining = cooling(now) ? coolFor - (now - coolFrom) : 0;
        if (!probeValid(now)) {
            const uint32_t added = airMs > BLIND_MAX_MS / BLIND_FACTOR ? BLIND_MAX_MS : airMs * BLIND_FACTOR;
            remaining = remaining + added > BLIND_MAX_MS ? BLIND_MAX_MS : remaining + added;
        }
        coolFrom    = now;
        coolFor     = remaining > COOLDOWN_MS ? remaining : COOLDOWN_MS;
    }

    // Called regularly: an old reading no longer decides anything.
    bool fanNeeded(uint32_t now) {
        if (coolFor && !cooling(now)) coolFor = 0;
        if (measured && !probeValid(now)) {
            measured = false;
            if (hot || blocked) { coolFrom = now; coolFor = BLIND_MAX_MS; }
            hot = blocked = false;
        }
        return hot || cooling(now);
    }

    bool    txBlocked() const               { return blocked; }
    bool    probeValid(uint32_t now) const  { return measured && now - lastRead <= PROBE_VALID_MS; }
    float   temperature() const             { return lastC; }

private:
    bool cooling(uint32_t now) const { return coolFor && now - coolFrom < coolFor; }

    float       lastC       = 0.0f;
    uint32_t    lastRead    = 0;
    uint32_t    coolFrom    = 0;
    uint32_t    coolFor     = 0;
    bool        measured    = false;
    bool        hot         = false;
    bool        blocked     = false;
};

#endif
