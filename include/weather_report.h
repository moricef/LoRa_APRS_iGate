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
#ifndef WEATHER_REPORT_H_
#define WEATHER_REPORT_H_

#include <cmath>
#include <cstdio>
#include <string>

// Weather data that follows a compressed position (APRS 1.2, chapter 12).
// The wind is part of the position itself (csT), so the DIR/SPD extension of
// the uncompressed format must not be repeated here. Gust and temperature are
// mandatory, unknown values are sent as dots.
namespace WeatherReport {

inline std::string field(const char* format, long value, long low, long high, const char* unknown) {
    if (value < low || value > high) return unknown;
    char text[8];
    std::snprintf(text, sizeof(text), format, value);
    return text;
}

inline std::string temperature(float fahrenheit) {      // -01 to -99 below zero
    return std::isnan(fahrenheit) ? "..." : field("%03ld", (long)fahrenheit, -99, 999, "...");
}

inline std::string humidity(float percent) {            // 00 means 100 %, so 0 % is sent as 01
    if (std::isnan(percent) || percent < 0) return "..";
    const long value = percent < 1 ? 1 : (long)percent;
    return value == 100 ? "00" : field("%02ld", value, 1, 99, "..");
}

inline std::string pressure(float hPa) {                // tenths of hPa
    return std::isnan(hPa) ? "....." : field("%05ld", (long)(hPa * 10), 1, 99999, ".....");
}

inline std::string noData() { return "g...t..."; }

inline std::string data(const std::string& temperature, const std::string& humidity, const std::string& pressure) {
    return "g...t" + temperature + "h" + humidity + "b" + pressure;
}

} // namespace WeatherReport

#endif
