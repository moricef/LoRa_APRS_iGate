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

/*___________________________________________________________________

██╗       ██████╗ ██████╗  █████╗      █████╗ ██████╗ ██████╗ ███████╗
██║      ██╔═══██╗██╔══██╗██╔══██╗    ██╔══██╗██╔══██╗██╔══██╗██╔════╝
██║      ██║   ██║██████╔╝███████║    ███████║██████╔╝██████╔╝███████╗
██║      ██║   ██║██╔══██╗██╔══██║    ██╔══██║██╔═══╝ ██╔══██╗╚════██║
███████╗ ╚██████╔╝██║  ██║██║  ██║    ██║  ██║██║     ██║  ██║███████║
╚══════╝  ╚═════╝ ╚═╝  ╚═╝╚═╝  ╚═╝    ╚═╝  ╚═╝╚═╝     ╚═╝  ╚═╝╚══════╝

                ██╗ ██████╗  █████╗ ████████╗███████╗
                ██║██╔════╝ ██╔══██╗╚══██╔══╝██╔════╝
                ██║██║  ███╗███████║   ██║   █████╗  
                ██║██║   ██║██╔══██║   ██║   ██╔══╝  
                ██║╚██████╔╝██║  ██║   ██║   ███████╗
                ╚═╝ ╚═════╝ ╚═╝  ╚═╝   ╚═╝   ╚══════╝


                    Ricardo Guzman - CA2RXU
           https://github.com/richonguzman/LoRa_APRS_iGate
              (donations : http://paypal.me/richonguzman)
___________________________________________________________________*/

#include <ElegantOTA.h>
#include <TinyGPS++.h>
#include <Arduino.h>
#include <WiFiClient.h>
#include <vector>
#include "configuration.h"
#include "network_manager.h"
#include "aprs_is_utils.h"
#include "aprs_json_utils.h"
#include "aprs_telemetry_rx.h"
#include "aprs_telemetry_persistence.h"
#include "station_utils.h"
#include "battery_utils.h"
#include "board_pinout.h"
#include "syslog_utils.h"
#include "rxt_syslog.h"
#include "power_utils.h"
#include "thermal_utils.h"
#include "sleep_utils.h"
#include "mqtt_utils.h"
#include "lora_utils.h"
#include "lacf_test.h"
#include "wifi_utils.h"
#include "digi_utils.h"
#include "gps_utils.h"
#include "web_utils.h"
#include "tnc_utils.h"
#include "ntp_utils.h"
#include "sd_utils.h"
#include "wx_utils.h"
#include "display.h"
#include "utils.h"
#include "rf_ota.h"
#include "rf_route.h"
#include "remote_config.h"
#include "rf_test.h"
#include "freq_cal.h"
#ifdef HAS_A7670
    #include "A7670_utils.h"
#endif

// External hook for RXT / TTH tracking from lora_utils.cpp
extern unsigned long rxCompletedMillis;

String              versionDate             = "2026-09-29";
#ifdef RFOTA_LABEL
String              versionNumber           = "4.0.2RXT-" RFOTA_LABEL;
#else
String              versionNumber           = "4.0.2RXT";
#endif
Configuration       Config;
WiFiClient          aprsIsClient;
WiFiClient          mqttClient;
#ifdef HAS_GPS
    HardwareSerial  gpsSerial(1);
    TinyGPSPlus     gps;
    uint32_t        gpsSatelliteTime        = 0;
    bool            gpsInfoToggle           = false;
#endif

NetworkManager      *networkManager;

bool                isUpdatingOTA           = false;
uint32_t            lastBatteryCheck        = 0;

bool                backupDigiMode          = false;
bool                modemLoggedToAPRSIS     = false;

#ifdef HAS_EPAPER
    uint32_t        lastEpaperTime          = 0;
    extern String   lastEpaperText;
#endif

std::vector<ReceivedPacket> receivedPackets;
std::vector<LoRa_Utils::RxtDashboardEntry> rxtDashboardEntries;
APRS_Telemetry_RX::Store aprsTelemetryStore;

String firstLine, secondLine, thirdLine, fourthLine, fifthLine, sixthLine, seventhLine;


void setup() {
    #ifdef ENABLE_RF_OTA
        Serial.setRxBufferSize(2048); // bench bridge lines reach 514 characters
    #endif
    Serial.begin(115200);
    RF_OTA::earlyBoot();
    RF_ROUTE::recoverConfiguration();
    Config.setup();
    REMOTE_CONFIG::setupRollback();
    APRS_Telemetry_Persistence::load(aprsTelemetryStore);
    networkManager = new NetworkManager();
    networkManager->setup();
    if (Config.wifiAutoAP.enabled) {
        networkManager->setAPTimeout(Config.wifiAutoAP.timeout * 60 * 1000); // Convert minutes to milliseconds
    }
    networkManager->setHostName("iGATE-" + Config.callsign);
    POWER_Utils::setup();
    Utils::setupDisplay();
    LoRa_Utils::setup();
    SD_Utils::setup();
    Utils::validateFreqs();
    GPS_Utils::setup();
    FREQ_CAL::setup();
    STATION_Utils::loadBlacklistAndManagers();
    Utils::startupDelay();
    SLEEP_Utils::setup();
    WIFI_Utils::setup();
    NTP_Utils::setup();
    SYSLOG_Utils::setup();
    WX_Utils::setup();
    APRS_JSON_Utils::setup();
    WEB_Utils::setup();
    TNC_Utils::setup();
    MQTT_Utils::setup();
    #ifdef HAS_A7670
        A7670_Utils::setup();
    #endif
    Utils::checkRebootMode();
    APRS_IS_Utils::firstConnection();
    SLEEP_Utils::checkSerial();
    RF_ROUTE::begin();
    RF_OTA::begin();
}

void loop() {
    THERMAL_Utils::loop();
    RF_OTA::tick();RF_ROUTE::tick();
    REMOTE_CONFIG::loopRollback();
    if (Config.digi.ecoMode == 1) {
        SLEEP_Utils::checkWakeUpFlag();
        if (!RF_OTA::busy()) Utils::checkBeaconInterval();
        STATION_Utils::processOutputPacketBufferUltraEcoMode();
        Utils::checkSleepByLowBatteryVoltage(1);
        SLEEP_Utils::startSleeping();
    } else {
        GPS_Utils::loop();
        networkManager->loop();

        if (isUpdatingOTA) {
            RF_TEST::stop("firmware update");
            FREQ_CAL::stop("Stopped: firmware update");
            ElegantOTA.loop();
            return; // Don't process IGate and Digi during OTA update
        }

        if (RF_OTA::busy() || RF_ROUTE::busy()) {
            // Keep the radio and network alive, but avoid APRS transmissions
            // and display/sensor work between stop-and-wait OTA blocks.
            const String controlPacket=LoRa_Utils::receivePacket();
            if(!RF_OTA::handleAprsControl(controlPacket))RF_OTA::forwardRendezvousControl(controlPacket);
            RF_OTA::tick();RF_ROUTE::tick();
            return;
        }

        if (RF_TEST::busy()) {      // no beacon, relay nor gateway traffic during a transmission test
            RF_TEST::loop();
            return;
        }

        FREQ_CAL::loop();
        if (FREQ_CAL::transmitting()) return;

        #ifdef HAS_GPS
            if (Config.beacon.gpsActive) {
                if (millis() - gpsSatelliteTime > 5000) {
                    gpsInfoToggle = !gpsInfoToggle;
                    gpsSatelliteTime = millis();
                }
                if (gpsInfoToggle) {
                    thirdLine = "Satellite(s): ";
                    String gpsData = String(gps.satellites.value());
                    if (gpsData.length() < 2) gpsData = "0" + gpsData;  // Ensure two-digit formatting
                    thirdLine += gpsData;
                } else {
                    thirdLine = Utils::getLocalIP();
                }
            } else {
                thirdLine = Utils::getLocalIP();
            }
        #else
            thirdLine = Utils::getLocalIP();
        #endif

        #ifdef HAS_A7670
            // TODO: Make this part of Network manager, and use ESP-IDF network stack instead manual AT commands
            if (Config.aprs_is.active && !modemLoggedToAPRSIS) A7670_Utils::APRS_IS_connect();
        #else
            WIFI_Utils::checkWiFi();
            if (networkManager->isConnected()) {
                if (Config.aprs_is.active && !aprsIsClient.connected()) APRS_IS_Utils::connect();
                if (Config.mqtt.active && !mqttClient.connected()) MQTT_Utils::connect();
            }
        #endif

        NTP_Utils::update();
        TNC_Utils::loop();
        MQTT_Utils::loop();

        Utils::checkDisplayInterval();
        if (!RF_OTA::busy() && !RF_ROUTE::serviceHeld()) Utils::checkBeaconInterval();

        APRS_IS_Utils::updateWiFiAPRSISDisplayInfo();   // WiFi / APRS-IS status line (wakes display only on status change)

        String packet = "";
        String jsonPacket = "";
        if (Config.loramodule.rxActive) {
            packet = LoRa_Utils::receivePacket(&jsonPacket); // We need to fetch LoRa packet above APRSIS and Digi
        }

        LoRa_Utils::RxtRxContext crcError;
        const bool hasCrcError = LoRa_Utils::takeCrcError(crcError);
        if (Config.digi.ecoMode == 0 && hasCrcError) {
            TNC_Utils::sendCrcError(crcError);
        }

        // A CRC-valid payload rejected by syntax or application policy must
        // still be transported by the raw reception stream. Keep all existing
        // APRS consumers gated by the normal packet value.
        if (Config.digi.ecoMode == 0 && packet == "" && jsonPacket != "") {
            const LoRa_Utils::RxtRxContext localRx = LoRa_Utils::captureRxtRxContext();
            const String rawRxtField = LoRa_Utils::getLastRxtField();
            const std::vector<LoRa_Utils::RxtHopMetric> hopMetrics =
                LoRa_Utils::getDecodedRxtMetrics(jsonPacket);
            APRS_JSON_Utils::recordRx(jsonPacket, localRx, rawRxtField, hopMetrics);
        }

        if (packet != "") {
            if (RF_OTA::handleAprsControl(packet)) return;
            // Snapshot the measurements made by this receiver before any
            // subsequent processing or RF transmission can change state.
            const LoRa_Utils::RxtRxContext localRx = LoRa_Utils::captureRxtRxContext();

            if (Config.digi.ecoMode == 0) {
                aprsTelemetryStore.ingest(packet.c_str(), NTP_Utils::getFormatedTime().c_str(), millis());
                APRS_Telemetry_Persistence::remember(packet);
            }

            if (Config.aprs_is.active) {    // If APRSIS enabled
                APRS_IS_Utils::processLoRaPacket(packet); // Send received packet to APRSIS
            }

            // Local queries/commands must work without APRS-IS or a digi role.
            // The consumer checks the digi and TX settings before any relay.
            DIGI_Utils::processLoRaPacket(packet);

            // Decode the RXT hop chain once per received packet, shared by
            // both TNC output paths below. Cheap regardless of whether
            // either path actually has a listener -- if neither is enabled
            // the result is simply unused.
            std::vector<LoRa_Utils::RxtHopMetric> hopMetrics = LoRa_Utils::getDecodedRxtMetrics(packet);

            String rawRxtField = LoRa_Utils::getLastRxtField();
            if (Config.digi.ecoMode == 0) {
                APRS_JSON_Utils::recordRx(packet, localRx, rawRxtField, hopMetrics);
            }
            if (rawRxtField.length() > 0 && Config.syslog.active) {
                // Follows the "RX /" line already sent for this packet (see rxt_syslog.h).
                std::vector<RXT_Syslog::Hop> hops;
                for (const LoRa_Utils::RxtHopMetric& hop : hopMetrics) {
                    hops.push_back({hop.fromNode.c_str(), hop.toNode.c_str(), hop.hasData, hop.rssi, hop.snr, hop.fo, hop.tth});
                }
                const int gt = packet.indexOf('>');
                const String source = gt > 0 ? packet.substring(0, gt) : String("UNKNOWN");
                SYSLOG_Utils::logRxt(RXT_Syslog::format(source.c_str(), hops).c_str());
            }
            if (Config.digi.ecoMode == 0 && rawRxtField.length() > 0) {
                if (rxtDashboardEntries.size() >= 10) {
                    rxtDashboardEntries.erase(rxtDashboardEntries.begin());
                }
                LoRa_Utils::RxtDashboardEntry entry;
                entry.rxTime           = NTP_Utils::getFormatedTime();
                entry.receivedAtMillis = millis();
                entry.packet          = LoRa_Utils::stripRxtTrailer(packet);
                entry.rawTuples       = rawRxtField;
                entry.localRssi       = localRx.rssi;
                entry.localSnr        = localRx.snr;
                entry.localFo         = localRx.fo;
                entry.hops            = hopMetrics;
                rxtDashboardEntries.push_back(entry);
            }

            #ifdef RXT_RAW_DEBUG
            // Temporary diagnostic: shows exactly what was in the raw RXT
            // trailer field (if anything) at the moment it was decoded for
            // this packet. Uses the existing plain getter rather than any
            // print from lora_utils.cpp, so the radio-interface layer still
            // never writes to a local client. Remove or leave #undef'd once
            // the field-population timing question is resolved.
            Serial.println("[RXT-RAW] len=" + String(rawRxtField.length()) + " field=\"" + rawRxtField + "\"");
            #endif

            if (Config.tnc.enableServer) TNC_Utils::sendToClients(packet, true, hopMetrics);    // Send received packet to TNC KISS
            if (Config.tnc.enableSerial) TNC_Utils::sendToSerial(packet, true, hopMetrics);     // Send received packet to Serial KISS
            if (Config.mqtt.active) MQTT_Utils::sendToMqtt(packet);                 // Send received packet to MQTT

            SD_Utils::endEntry();       // digi decision is known by now, write the SD log line
        }

        if (Config.aprs_is.active) APRS_IS_Utils::listenAPRSIS();          // listen received packet from APRSIS

        if (!RF_OTA::busy() && !RF_ROUTE::serviceHeld()) STATION_Utils::processOutputPacketBuffer();
#ifdef LACF_RF_TEST
        LACF_Test::loop();
#endif

        #ifdef HAS_EPAPER   // Only consider updating every 10 seconds (when data to show is different from before)
            if(lastEpaperTime == 0 || millis() - lastEpaperTime > 10000) {
                String posibleEpaperText = firstLine + secondLine + thirdLine + fourthLine + fifthLine + sixthLine + seventhLine;
                if (lastEpaperText != posibleEpaperText) {
                    displayShow(firstLine, secondLine, thirdLine, fourthLine, fifthLine, sixthLine, seventhLine, 0);
                    lastEpaperText = posibleEpaperText;
                    lastEpaperTime = millis();
                }
            }
        #else
            displayShow(firstLine, secondLine, thirdLine, fourthLine, fifthLine, sixthLine, seventhLine, 0);
        #endif

        Utils::checkRebootTime();
        Utils::checkSleepByLowBatteryVoltage(1);
    }
}
