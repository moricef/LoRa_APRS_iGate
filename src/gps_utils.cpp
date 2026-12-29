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

#include <APRSPacketLib.h>
#include <TinyGPS++.h>
#include <WiFi.h>
#include "configuration.h"
#include "board_pinout.h"
#include "gps_utils.h"
#include "ntp_utils.h"
#include "gps_fix.h"
#include "display.h"
#include "utils.h"

#ifdef GPS_BAUDRATE
    #define GPS_BAUD    GPS_BAUDRATE
#else
    #define GPS_BAUD    9600
#endif

extern Configuration    Config;
extern HardwareSerial   gpsSerial;
extern TinyGPSPlus      gps;
extern bool             stationCallsignIsValid;
String                  distance, iGateBeaconPacket, iGateLoRaBeaconPacket;


namespace GPS_Utils {

    String getiGateLoRaBeaconPacket() {
        return iGateLoRaBeaconPacket;
    }

    void generateBeacons() {
        String beaconPacket = APRSPacketLib::generateBasePacket(Config.callsign, "APLRG1", Config.beacon.path);
        String encodedGPS   = APRSPacketLib::encodeGPSIntoBase91(Config.beacon.latitude, Config.beacon.longitude, 0, 0, Config.beacon.symbol, false, 0, true, Config.beacon.ambiguityLevel);

        if (Config.callsign.indexOf("NOCALL-10") != 0) {
            if (!stationCallsignIsValid) {
                displayShow("***** ERROR ******", "CALLSIGN = NOT VALID!", "", "Only Rx Mode Active", 3000);
                Config.loramodule.txActive  = false;
                Config.aprs_is.messagesToRF = false;
                Config.aprs_is.objectsToRF  = false;
                Config.beacon.sendViaRF     = false;
                Config.digi.mode            = 0;
                Config.digi.backupDigiMode  = false;
            } else if (stationCallsignIsValid && Config.tacticalCallsign != "") {
                beaconPacket = APRSPacketLib::generateBasePacket(Config.tacticalCallsign, "APLRG1", Config.beacon.path);
                Config.aprs_is.active       = false;
                Config.beacon.sendViaAPRSIS = false;
                Config.digi.backupDigiMode  = false;
            }
        } else {
            Config.beacon.sendViaAPRSIS = false;
            Config.beacon.sendViaRF     = false;
        }

        iGateBeaconPacket       = beaconPacket;
        iGateBeaconPacket       += ",qAC:=";
        iGateBeaconPacket       += Config.beacon.overlay;
        iGateBeaconPacket       += encodedGPS;

        iGateLoRaBeaconPacket   = beaconPacket;
        iGateLoRaBeaconPacket   += ":=";
        iGateLoRaBeaconPacket   += Config.beacon.overlay;
        iGateLoRaBeaconPacket   += encodedGPS;
    }

    double calculateDistanceTo(double latitude, double longitude) {
        return TinyGPSPlus::distanceBetween(Config.beacon.latitude,Config.beacon.longitude, latitude, longitude) / 1000.0;
    }

    String buildDistanceAndComment(float latitude, float longitude, const String& comment) {
        distance = String(calculateDistanceTo(latitude, longitude),1);

        String distanceAndComment = String(latitude,5);
        distanceAndComment += "N / ";
        distanceAndComment += String(longitude,5);
        distanceAndComment += "E / ";
        distanceAndComment += distance;
        distanceAndComment += "km";

        if (comment != "") {
            distanceAndComment += " / ";
            distanceAndComment += comment;
        }
        return distanceAndComment;

    }

    #ifdef HAS_GPS
        bool            positionKnown       = false;
        double          goodLatitude        = 0.0;
        double          goodLongitude       = 0.0;
        uint32_t        lastRead            = 0;

        portMUX_TYPE    statusMux           = portMUX_INITIALIZER_UNLOCKED;
        Status          shared;
        uint32_t        lastSentence        = 0;
        uint32_t        lastPosition        = 0;
        uint32_t        lastClock           = 0;

        #ifdef GPS_PPS_PIN
            portMUX_TYPE        ppsMux      = portMUX_INITIALIZER_UNLOCKED;
            volatile int64_t    ppsTime     = 0;
            volatile bool       ppsSteady   = false;    // the last two pulses are one second apart

            void IRAM_ATTR onPps() {
                // The slow end of the pulse, 100 ms later, raises this interrupt again many times.
                const int64_t now = esp_timer_get_time();
                portENTER_CRITICAL_ISR(&ppsMux);
                const int64_t interval = now - ppsTime;
                if (interval > 500000) {
                    ppsSteady   = interval > 990000 && interval < 1010000;
                    ppsTime     = now;
                }
                portEXIT_CRITICAL_ISR(&ppsMux);
            }
        #endif

        void updateClock() {
            if (gps.time.centisecond() != 0) return;
            const int64_t epoch = GPS_Fix::toEpoch(gps.date.year(), gps.date.month(), gps.date.day(), gps.time.hour(), gps.time.minute(), gps.time.second());
            #ifdef GPS_PPS_PIN
                portENTER_CRITICAL(&ppsMux);
                const int64_t pulse = ppsSteady ? ppsTime : 0;
                portEXIT_CRITICAL(&ppsMux);
                const int64_t now = GPS_Fix::timeNow(epoch, true, pulse == 0 ? -1 : esp_timer_get_time() - pulse);
            #else
                const int64_t now = GPS_Fix::timeNow(epoch, false, 0);
            #endif
            if (now <= 0) return;
            NTP_Utils::setFromGPS(now);
            portENTER_CRITICAL(&statusMux);
            shared.clockSet = true;
            lastClock       = millis();
            portEXIT_CRITICAL(&statusMux);
        }

        bool goodFix() {
            return GPS_Fix::isGood(gps.location.isValid(), gps.location.age(), gps.satellites.value(), gps.hdop.hdop(), gps.location.lat(), gps.location.lng());
        }
    #endif

    #ifdef HAS_GPS
        void shareStatus(bool good) {
            const uint32_t  satellites  = gps.satellites.isValid() ? gps.satellites.value() : 0;
            const float     hdop        = gps.hdop.isValid() ? gps.hdop.hdop() : 0.0f;
            const uint32_t  now         = millis();
            const uint32_t  age         = good ? gps.location.age() : 0;
            portENTER_CRITICAL(&statusMux);
            shared.receiving    = true;
            shared.satellites   = satellites;
            shared.hdop         = hdop;
            lastSentence        = now;
            if (good) {
                shared.positionKnown    = true;
                shared.latitude         = goodLatitude;
                shared.longitude        = goodLongitude;
                lastPosition            = now - age;
            }
            portEXIT_CRITICAL(&statusMux);
        }
    #endif

    Status status() {
        Status copy;
        #ifdef HAS_GPS
            portENTER_CRITICAL(&statusMux);
            copy                    = shared;
            const uint32_t now      = millis();
            copy.receiving          = copy.receiving && now - lastSentence < 10000;
            copy.positionAgeMs      = now - lastPosition;
            copy.clockAgeMs         = now - lastClock;
            portEXIT_CRITICAL(&statusMux);
        #endif
        return copy;
    }

    void setup() {
        #ifdef HAS_GPS
            if (Config.beacon.gpsActive && Config.digi.ecoMode != 1) {
                gpsSerial.setRxBufferSize(2048);    // two seconds at 9600 baud, for the time spent transmitting
                gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_TX, GPS_RX);
                #ifdef GPS_PPS_PIN
                    pinMode(GPS_PPS_PIN, INPUT);
                    attachInterrupt(digitalPinToInterrupt(GPS_PPS_PIN), onPps, RISING);
                #endif
            }
        #endif
        generateBeacons();
    }

    void loop() {
        #ifdef HAS_GPS
            if (!Config.beacon.gpsActive || Config.digi.ecoMode == 1) return;
            // After a long pause (transmission, display), the waiting sentences are old:
            // their position is still good, but not their time.
            const bool fresh = millis() - lastRead < 100;
            lastRead = millis();
            while (gpsSerial.available() > 0) {
                if (!gps.encode(gpsSerial.read())) continue;
                const bool good = goodFix();
                if (good) {
                    goodLatitude    = gps.location.lat();
                    goodLongitude   = gps.location.lng();
                    positionKnown   = true;
                }
                shareStatus(good);
                if (!good) continue;
                if (gps.date.isUpdated()) {     // RMC sentence: date and time together
                    gps.date.value();
                    if (fresh) updateClock();
                }
            }
        #endif
    }

    bool hasPosition() {
        #ifdef HAS_GPS
            return positionKnown;
        #else
            return false;
        #endif
    }

    double latitude() {
        #ifdef HAS_GPS
            return goodLatitude;
        #else
            return 0.0;
        #endif
    }

    double longitude() {
        #ifdef HAS_GPS
            return goodLongitude;
        #else
            return 0.0;
        #endif
    }

}