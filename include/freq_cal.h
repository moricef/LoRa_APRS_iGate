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

#ifndef FREQ_CAL_H_
#define FREQ_CAL_H_

#include <Arduino.h>
#include "board_pinout.h"

// Needs the GNSS pulse per second and the BUSY pin of an SX1262.
#if defined(HAS_GPS) && defined(GPS_PPS_PIN) && defined(HAS_SX1262) && defined(HAS_1W_LORA)
    #define HAS_FREQ_CAL
#endif

// Measures the frequency error of this station (see freq_cal_math.h).
// Started by the operator only; the result is kept over restarts.
namespace FREQ_CAL {

    struct Status {
        bool        running     = false;
        const char* step        = "";       // what it is doing, or why the last run gave nothing
        bool        known       = false;
        float       errorPpm    = 0.0f;
        uint32_t    measuredAt  = 0;        // Unix time, 0 when the clock was not set
    };

    void        setup();
    const char* start(uint32_t frequencyHz);    // nullptr, or why it cannot start
    void        stop(const char* reason);
    void        loop();
    bool        transmitting();                 // replaces the ordinary service in the main loop
    Status      status();

}

#endif
