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

#ifndef GPS_FIX_H_
#define GPS_FIX_H_

#include <stdint.h>

// Decisions on received GPS data, without any Arduino dependency (host tested).
namespace GPS_Fix {

    constexpr uint32_t  MIN_SATELLITES  = 6;
    constexpr float     MAX_HDOP        = 5.0f;
    constexpr uint32_t  MAX_AGE_MS      = 10000;

    inline bool isGood(bool valid, uint32_t ageMs, uint32_t satellites, float hdop, double latitude, double longitude) {
        return valid && ageMs <= MAX_AGE_MS && satellites >= MIN_SATELLITES && hdop > 0.0f && hdop <= MAX_HDOP &&
               !(latitude == 0.0 && longitude == 0.0);
    }

    // UTC date and time to Unix seconds, 0 when they cannot be right.
    inline int64_t toEpoch(int year, int month, int day, int hour, int minute, int second) {
        if (year < 2026 || year > 2079 || month < 1 || month > 12 || day < 1 || day > 31) return 0;
        if (hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59) return 0;
        const int y         = month <= 2 ? year - 1 : year;
        const int era       = y / 400;
        const int yoe       = y - era * 400;
        const int doy       = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
        const int64_t days  = (int64_t)era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
        return days * 86400 + hour * 3600 + minute * 60 + second;
    }

    // Time at the moment a whole-second sentence is read, in microseconds since 1970.
    // With PPS, the second started at the last pulse. Returns 0 when that pulse
    // cannot be the one of this sentence: too recent, too old, or none.
    inline int64_t timeNow(int64_t epoch, bool hasPps, int64_t sincePulseUs) {
        if (epoch <= 0) return 0;
        if (!hasPps) return epoch * 1000000;
        if (sincePulseUs < 20000 || sincePulseUs > 900000) return 0;
        return epoch * 1000000 + sincePulseUs;
    }

}

#endif
