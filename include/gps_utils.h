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

#ifndef GPS_UTILS_H_
#define GPS_UTILS_H_

#include <Arduino.h>


namespace GPS_Utils {

    // Copy of the receiver state for the WebUI, which runs in another task.
    struct Status {
        bool        receiving       = false;    // valid sentences within the last 10 seconds
        uint32_t    satellites      = 0;
        float       hdop            = 0.0f;
        bool        positionKnown   = false;
        double      latitude        = 0.0;
        double      longitude       = 0.0;
        uint32_t    positionAgeMs   = 0;
        bool        clockSet        = false;
        uint32_t    clockAgeMs      = 0;        // since GPS time last checked the clock
    };

    String  getiGateLoRaBeaconPacket();
    void    generateBeacons();
    String  buildDistanceAndComment(float latitude, float longitude, const String& comment);

    void    setup();
    void    loop();     // reads the receiver, keeps the last good position and the clock
    bool    hasPosition();
    double  latitude();
    double  longitude();
    Status  status();

}

#endif