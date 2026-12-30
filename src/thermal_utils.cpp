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

#include <Arduino.h>
#include "board_pinout.h"
#include "fan_control.h"
#include "thermal_utils.h"
#include "utils.h"

namespace THERMAL_Utils {

#if defined(FAN_PIN) && defined(TEMP_PIN)
    static FanControl   control;
    static bool         fanOn       = false;
    static bool         wasBlocked  = false;
    static uint32_t     lastProbe   = 0;

    static String temperatureText() {
        return control.probeValid(millis()) ? String(control.temperature(), 1) + " C" : String("no temperature");
    }

    static void setFan(bool on) {
        if (fanOn == on) return;
        fanOn = on;
        digitalWrite(FAN_PIN, on ? HIGH : LOW);
        Utils::println(String("[FAN] ") + (on ? "on, " : "off, ") + temperatureText());
    }

    static void probe() {
        uint32_t sum = 0, count = 0;
        for (int i = 0; i < 5; i++) {
            const uint32_t millivolts = analogReadMilliVolts(TEMP_PIN);
            if (!isnan(FanControl::celsius(millivolts))) { sum += millivolts; count++; }
        }
        if (count) control.reading(FanControl::celsius(sum / count), millis());
        lastProbe = millis();
    }

    void setup() {
        pinMode(FAN_PIN, OUTPUT);
        digitalWrite(FAN_PIN, LOW);
        pinMode(TEMP_PIN, INPUT);
        analogSetPinAttenuation(TEMP_PIN, ADC_11db);
        probe();
        Serial.println("[FAN] ready, " + temperatureText());
    }

    void loop() {
        if (millis() - lastProbe >= 30000) probe();
        setFan(control.fanNeeded(millis()));
        if (control.txBlocked() != wasBlocked) {
            wasBlocked = control.txBlocked();
            Utils::println(String("[FAN] transmission ") + (wasBlocked ? "stopped, " : "allowed again, ") + temperatureText());
        }
    }

    void transmissionStarts()               { setFan(true); }
    void transmissionEnds(uint32_t airMs)   { control.transmitted(airMs, millis()); }
    void fanOff()                           { setFan(false); }
    bool transmissionBlocked()              { return control.txBlocked(); }
#else
    void setup() {}
    void loop() {}
    void transmissionStarts() {}
    void transmissionEnds(uint32_t) {}
    void fanOff() {}
    bool transmissionBlocked() { return false; }
#endif

}
