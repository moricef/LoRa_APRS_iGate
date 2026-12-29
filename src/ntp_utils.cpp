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

#include <esp_sntp.h>
#include <sys/time.h>
#include "configuration.h"
#include "network_manager.h"
#include "ntp_utils.h"
#include "time.h"


extern      Configuration  Config;
extern      NetworkManager *networkManager;
bool        ntpStarted  = false;
bool        ntpSynced   = false;
bool        gpsTimeSet  = false;


namespace NTP_Utils {

    bool setup() {
        if (networkManager->isConnected() && Config.digi.ecoMode == 0 && Config.callsign != "NOCALL-10") {
            sntp_set_sync_interval(3 * 60 * 60 * 1000);         // Update interval 3 hours (ESP32 internal clock drift is negligible in that time)
            // SNTP runs in background (DNS + retries) and never blocks the loop
            if (Config.ntp.timezone.length() > 0) {
                Serial.println("[NTP] Setting up, TZ rule: " + Config.ntp.timezone + " Server: " + Config.ntp.server);
                configTzTime(Config.ntp.timezone.c_str(), Config.ntp.server.c_str());
            } else {
                long gmt = Config.ntp.gmtCorrection * 3600;
                Serial.println("[NTP] Setting up, TZ offset: " + String(gmt) + " Server: " +  Config.ntp.server);
                configTime(gmt, 0, Config.ntp.server.c_str());
            }
            ntpStarted = true;
            return true;
        }
        return false;
    }

    void update() {
        if (!networkManager->isConnected() || Config.digi.ecoMode != 0 || Config.callsign == "NOCALL-10") {
            return;
        }
        if (!ntpStarted) {
            if (!setup()) {
                return;
            }
        }
        if (!ntpSynced && !gpsTimeSet) {
            struct tm timeinfo;
            if (getLocalTime(&timeinfo, 0)) {
                ntpSynced = true;
                Serial.println("[NTP] Time synced: " + getFormatedTime());
            }
        }
    }

    // GPS time wins over SNTP: it corrects the clock again after each SNTP update.
    void setFromGPS(int64_t nowUs) {
        struct timeval tv;
        gettimeofday(&tv, nullptr);
        const int64_t errorUs = (int64_t)tv.tv_sec * 1000000 + tv.tv_usec - nowUs;
        if (gpsTimeSet && llabs(errorUs) < 20000) return;
        if (!ntpStarted && !gpsTimeSet) {       // no network yet: SNTP has not set the time zone
            String zone = Config.ntp.timezone;
            if (zone.length() == 0) {
                char offset[20];
                const long west = -(long)(Config.ntp.gmtCorrection * 3600);     // POSIX counts west of Greenwich
                snprintf(offset, sizeof(offset), "UTC%s%ld:%02ld", west < 0 ? "-" : "", labs(west) / 3600, labs(west) % 3600 / 60);
                zone = offset;
            }
            setenv("TZ", zone.c_str(), 1);
            tzset();
        }
        tv.tv_sec   = nowUs / 1000000;
        tv.tv_usec  = nowUs % 1000000;
        settimeofday(&tv, nullptr);
        gpsTimeSet  = true;
        Serial.printf("[GPS] Clock set, it was off by %.3f s\n", errorUs / 1e6);
    }

    // True once the system clock has been set by SNTP or GPS (used by the APRS JSON
    // stream to flag reliable timestamps).
    bool isSynchronized() {
        struct tm timeinfo;
        return (ntpStarted || gpsTimeSet) && getLocalTime(&timeinfo, 0);
    }

    String getFormatedTime() {
        if (Config.digi.ecoMode != 0) return "DigiEcoMode Active";
        struct tm timeinfo;
        if (!(ntpStarted || gpsTimeSet) || !getLocalTime(&timeinfo, 0)) return "";     // 0 ms: don't wait (default timeout would block 5 s)
        char formatedTime[9];
        strftime(formatedTime, sizeof(formatedTime), "%H:%M:%S", &timeinfo);
        return String(formatedTime);
    }

}
