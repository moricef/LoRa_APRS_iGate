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

#include <ArduinoJson.h>
#include "json_text.h"
#include "network_manager.h"
#include "configuration.h"
#include "rf_ota.h"
#include "rf_route.h"
#include "remote_auth.h"
#include "ota_signing.h"
#include "aprs_json_utils.h"
#include "ota_utils.h"
#include "web_utils.h"
#include "lacf_test.h"
#include "map_utils.h"
#include "display.h"
#include "utils.h"
#include "gps_utils.h"
#include "freq_cal.h"
#include "freq_cal_math.h"
#include "ntp_utils.h"
#include "board_pinout.h"
#include "lora_utils.h"
#include "aprs_telemetry_rx.h"
#include "sd_utils.h"


extern Configuration               Config;
extern NetworkManager              *networkManager;
extern uint32_t                    lastBeaconTx;
extern std::vector<ReceivedPacket> receivedPackets;
extern std::vector<LoRa_Utils::RxtDashboardEntry> rxtDashboardEntries;
extern APRS_Telemetry_RX::Store aprsTelemetryStore;

extern const char web_index_html[] asm("_binary_data_embed_index_html_gz_start");
extern const char web_index_html_end[] asm("_binary_data_embed_index_html_gz_end");
extern const size_t web_index_html_len = web_index_html_end - web_index_html;

extern const char web_style_css[] asm("_binary_data_embed_style_css_gz_start");
extern const char web_style_css_end[] asm("_binary_data_embed_style_css_gz_end");
extern const size_t web_style_css_len = web_style_css_end - web_style_css;

extern const char web_script_js[] asm("_binary_data_embed_script_js_gz_start");
extern const char web_script_js_end[] asm("_binary_data_embed_script_js_gz_end");
extern const size_t web_script_js_len = web_script_js_end - web_script_js;

extern const char web_bootstrap_css[] asm("_binary_data_embed_bootstrap_css_gz_start");
extern const char web_bootstrap_css_end[] asm("_binary_data_embed_bootstrap_css_gz_end");
extern const size_t web_bootstrap_css_len = web_bootstrap_css_end - web_bootstrap_css;

extern const char web_bootstrap_js[] asm("_binary_data_embed_bootstrap_js_gz_start");
extern const char web_bootstrap_js_end[] asm("_binary_data_embed_bootstrap_js_gz_end");
extern const size_t web_bootstrap_js_len = web_bootstrap_js_end - web_bootstrap_js;

extern const char web_leaflet_css[] asm("_binary_data_embed_leaflet_css_gz_start");
extern const char web_leaflet_css_end[] asm("_binary_data_embed_leaflet_css_gz_end");
extern const size_t web_leaflet_css_len = web_leaflet_css_end - web_leaflet_css;

extern const char web_leaflet_js[] asm("_binary_data_embed_leaflet_js_gz_start");
extern const char web_leaflet_js_end[] asm("_binary_data_embed_leaflet_js_gz_end");
extern const size_t web_leaflet_js_len = web_leaflet_js_end - web_leaflet_js;

// Declare external symbols for the embedded image data
extern const unsigned char favicon_data[] asm("_binary_data_embed_favicon_png_gz_start");
extern const unsigned char favicon_data_end[] asm("_binary_data_embed_favicon_png_gz_end");
extern const size_t favicon_data_len = favicon_data_end - favicon_data;

extern const unsigned char aprs_symbols_24_0_data[] asm("_binary_data_embed_aprs_symbols_24_0_png_gz_start");
extern const unsigned char aprs_symbols_24_0_data_end[] asm("_binary_data_embed_aprs_symbols_24_0_png_gz_end");
extern const size_t aprs_symbols_24_0_data_len = aprs_symbols_24_0_data_end - aprs_symbols_24_0_data;

extern const unsigned char aprs_symbols_24_1_data[] asm("_binary_data_embed_aprs_symbols_24_1_png_gz_start");
extern const unsigned char aprs_symbols_24_1_data_end[] asm("_binary_data_embed_aprs_symbols_24_1_png_gz_end");
extern const size_t aprs_symbols_24_1_data_len = aprs_symbols_24_1_data_end - aprs_symbols_24_1_data;

extern const unsigned char aprs_symbols_24_2_data[] asm("_binary_data_embed_aprs_symbols_24_2_png_gz_start");
extern const unsigned char aprs_symbols_24_2_data_end[] asm("_binary_data_embed_aprs_symbols_24_2_png_gz_end");
extern const size_t aprs_symbols_24_2_data_len = aprs_symbols_24_2_data_end - aprs_symbols_24_2_data;


namespace WEB_Utils {

    AsyncWebServer server(80);

    void handleNotFound(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(404, "text/plain", "Not found");
        response->addHeader("Cache-Control", "max-age=3600");
        request->send(response);
    }

    void handleStatus(AsyncWebServerRequest *request) {
        request->send(200, "text/plain", "OK");
    }

    void handleHome(AsyncWebServerRequest *request) {
        if(Config.webadmin.active && !request->authenticate(Config.webadmin.username.c_str(), Config.webadmin.password.c_str()))
            return request->requestAuthentication();

        AsyncWebServerResponse *response = request->beginResponse(200, "text/html", (const uint8_t*)web_index_html, web_index_html_len);
        response->addHeader("Content-Encoding", "gzip");
        request->send(response);
    }

    void handleFavicon(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(200, "image/x-icon", (const uint8_t*)favicon_data, favicon_data_len);
        response->addHeader("Content-Encoding", "gzip");
        request->send(response);
    }

    void handleAprsSymbols24Primary(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(
            200,
            "image/png",
            (const uint8_t*)aprs_symbols_24_0_data,
            aprs_symbols_24_0_data_len
        );
        response->addHeader("Content-Encoding", "gzip");
        response->addHeader("Cache-Control", "max-age=3600");
        request->send(response);
    }

    void handleAprsSymbols24Alternate(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(
            200,
            "image/png",
            (const uint8_t*)aprs_symbols_24_1_data,
            aprs_symbols_24_1_data_len
        );
        response->addHeader("Content-Encoding", "gzip");
        response->addHeader("Cache-Control", "max-age=3600");
        request->send(response);
    }

    void handleAprsSymbols24Overlay(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(
            200,
            "image/png",
            (const uint8_t*)aprs_symbols_24_2_data,
            aprs_symbols_24_2_data_len
        );
        response->addHeader("Content-Encoding", "gzip");
        response->addHeader("Cache-Control", "max-age=3600");
        request->send(response);
    }

    void handleReadConfiguration(AsyncWebServerRequest *request) {
        if(Config.webadmin.active && !request->authenticate(Config.webadmin.username.c_str(), Config.webadmin.password.c_str()))
            return request->requestAuthentication();

        File file = SPIFFS.open("/igate_conf.json");

        String fileContent;
        while(file.available()){
            fileContent += String((char)file.read());
        }

        JsonDocument data;
        if (deserializeJson(data, fileContent)) {
            request->send(500, "application/json", "{\"error\":\"invalid configuration\"}");
            return;
        }

        // Some settings can be changed at runtime by authenticated APRS
        // commands before COMMIT persists them.  Report the live values so a
        // refreshed WebUI reflects the state that is actually in effect,
        // while the remaining fields continue to come from the saved file.
        data["lora"]["txActive"]       = Config.loramodule.txActive;
        data["digi"]["ecoMode"]        = Config.digi.ecoMode;
        data["display"]["alwaysOn"]    = Config.display.alwaysOn;
        data["display"]["timeout"]     = Config.display.timeout;
        data["remoteManagement"]["authKeyConfigured"] = REMOTE_AUTH::configured();
        data["remoteManagement"]["authKeyFingerprint"] = REMOTE_AUTH::fingerprint();
#ifdef ENABLE_RF_ROUTE
        data["remoteManagement"]["routeKeySupported"]  = true;
        data["remoteManagement"]["routeKeyConfigured"] = RF_ROUTE::networkKeyConfigured();
        char routeFingerprint[7] = {};
        if (RF_ROUTE::networkKeyFingerprint(routeFingerprint)) data["remoteManagement"]["routeKeyFingerprint"] = routeFingerprint;
#else
        data["remoteManagement"]["routeKeySupported"]  = false;
#endif
#ifdef ENABLE_RF_OTA
        // Operator keys that sign radio update manifests (public keys only).
        data["otaSigning"]["supported"] = true;
        const auto signingPolicy = OTA_SIGNING::policy();
        data["otaSigning"]["required"]   = signingPolicy == OTA_SIGNING::Policy::Required;
        data["otaSigning"]["unreadable"] = signingPolicy == OTA_SIGNING::Policy::Unreadable;
        for (unsigned slot = 0; slot < labota::SIGNING_KEY_SLOTS; ++slot) {
            JsonObject key = data["otaSigning"]["keys"].add<JsonObject>();
            key["id"] = OTA_SIGNING::keyId(slot);
            key["fingerprint"] = OTA_SIGNING::fingerprint(slot);
            key["unreadable"] = OTA_SIGNING::slotState(slot) == OTA_SIGNING::Slot::Unreadable;
        }
#else
        data["otaSigning"]["supported"] = false;
#endif
        String responseBody;
        JSON_TEXT::serialize(data, responseBody);
        request->send(200, "application/json", responseBody);
    }

    void handleGnss(AsyncWebServerRequest *request) {
        if(Config.webadmin.active && !request->authenticate(Config.webadmin.username.c_str(), Config.webadmin.password.c_str()))
            return request->requestAuthentication();

        JsonDocument data;

        #ifdef HAS_GPS
            data["receiver"]    = true;
        #else
            data["receiver"]    = false;
        #endif
        #ifdef GPS_PPS_PIN
            data["pps"]         = true;
        #else
            data["pps"]         = false;
        #endif
        const GPS_Utils::Status gnss = GPS_Utils::status();
        data["active"]          = Config.beacon.gpsActive && Config.digi.ecoMode != 1;
        data["receiving"]       = gnss.receiving;
        data["satellites"]      = gnss.satellites;
        data["hdop"]            = gnss.hdop;
        if (gnss.positionKnown) {
            data["latitude"]        = gnss.latitude;
            data["longitude"]       = gnss.longitude;
            data["position_age_ms"] = gnss.positionAgeMs;
        }
        if (gnss.clockSet) data["clock_age_ms"] = gnss.clockAgeMs;
        data["time"]            = NTP_Utils::getFormatedTime();
        #ifdef HAS_FREQ_CAL
            const FREQ_CAL::Status calibration = FREQ_CAL::status();
            data["calibration"]["running"]  = calibration.running;
            data["calibration"]["step"]     = calibration.step;
            if (calibration.known) {
                data["calibration"]["error_ppm"]    = calibration.errorPpm;
                data["calibration"]["error_hz"]     = lround(calibration.errorPpm * (Config.loramodule.rxFreq / 1000000.0));
                data["calibration"]["measured_at"]  = calibration.measuredAt;
            }
        #endif

        String buffer;
        serializeJson(data, buffer);

        request->send(200, "application/json", buffer);
    }

    void handleFrequencyCalibration(AsyncWebServerRequest *request) {
        if(Config.webadmin.active && !request->authenticate(Config.webadmin.username.c_str(), Config.webadmin.password.c_str()))
            return request->requestAuthentication();
        const double mhz = request->hasParam("mhz", true) ? request->getParam("mhz", true)->value().toDouble() : 0.0;
        const char* problem = mhz > 0.0 && mhz < 4000.0 ? FREQ_CAL::start(uint32_t(lround(mhz * 1000000.0))) : "Enter a frequency in MHz";
        request->send(problem ? 409 : 200, "text/plain", problem ? problem : "Started");
    }

    void handleReceivedPackets(AsyncWebServerRequest *request) {
        JsonDocument data;

        for (int i = 0; i < receivedPackets.size(); i++) {
            data[i]["rxTime"]   = receivedPackets[i].rxTime;
            data[i]["age_ms"]   = static_cast<uint32_t>(millis() - receivedPackets[i].receivedAtMillis);
            data[i]["packet"]   = receivedPackets[i].packet;
            data[i]["RSSI"]     = receivedPackets[i].RSSI;
            data[i]["SNR"]      = receivedPackets[i].SNR;
        }

        String buffer;

        JSON_TEXT::serialize(data, buffer);

        request->send(200, "application/json", buffer);
    }

    void handleRxtDashboard(AsyncWebServerRequest *request) {
        JsonDocument data;
        const FREQ_CAL::Status calibration = FREQ_CAL::status();

        for (size_t i = 0; i < rxtDashboardEntries.size(); i++) {
            const LoRa_Utils::RxtDashboardEntry& entry = rxtDashboardEntries[i];
            data[i]["rx_time"] = entry.rxTime;
            data[i]["age_ms"]  = static_cast<uint32_t>(millis() - entry.receivedAtMillis);
            data[i]["packet"]   = entry.packet;
            data[i]["rxt_raw"]  = entry.rawTuples;
            data[i]["local"]["rssi_dbm"] = entry.localRssi;
            data[i]["local"]["snr_db"]   = entry.localSnr;
            data[i]["local"]["fo_hz"]    = entry.localFo;
            if (calibration.known) data[i]["local"]["tx_error_hz"] = FREQ_CAL::transmitterErrorHz(calibration.errorPpm, Config.loramodule.rxFreq, entry.localFo);

            for (size_t j = 0; j < entry.hops.size(); j++) {
                const LoRa_Utils::RxtHopMetric& hop = entry.hops[j];
                data[i]["rxt_hops"][j]["from"]     = hop.fromNode;
                data[i]["rxt_hops"][j]["to"]       = hop.toNode;
                data[i]["rxt_hops"][j]["has_data"] = hop.hasData;
                if (hop.hasData) {
                    data[i]["rxt_hops"][j]["raw"]      = hop.rawTuple;
                    data[i]["rxt_hops"][j]["rssi_dbm"] = hop.rssi;
                    data[i]["rxt_hops"][j]["snr_db"]   = hop.snr;
                    data[i]["rxt_hops"][j]["fo_hz"]    = hop.fo;
                    data[i]["rxt_hops"][j]["tth_ms"]   = hop.tth;
                }
            }
        }

        String buffer;
        JSON_TEXT::serialize(data, buffer);
        request->send(200, "application/json", buffer);
    }

    void handleAprsTelemetry(AsyncWebServerRequest *request) {
        JsonDocument data;
        size_t outputIndex = 0;

        for (const APRS_Telemetry_RX::Station& station : aprsTelemetryStore.stations()) {
            if (!station.hasData) continue;
            JsonObject item = data[outputIndex++].to<JsonObject>();
            item["station"] = station.callsign;
            item["rx_time"] = station.rxTime;
            item["age_ms"] = static_cast<uint32_t>(millis() - station.receivedAtMillis);
            item["sequence"] = station.sequence;
            item["format"] = station.format;
            if (station.project[0] != '\0') item["project"] = station.project.data();

            for (size_t i = 0; i < station.analogCount; ++i) {
                JsonObject channel = item["analog"][i].to<JsonObject>();
                channel["index"] = i + 1;
                channel["name"] = station.names[i][0] == '\0' ? "A" + String(i + 1) : station.names[i].data();
                channel["raw"] = station.analog[i];
                channel["value"] = APRS_Telemetry_RX::calibratedValue(station, i);
                if (station.units[i][0] != '\0') channel["unit"] = station.units[i].data();
                channel["calibrated"] = station.equations[i].defined;
            }

            if (station.hasDigital) {
                for (size_t i = 0; i < APRS_Telemetry_RX::kDigitalChannels; ++i) {
                    JsonObject channel = item["digital"][i].to<JsonObject>();
                    channel["index"] = i + 1;
                    const size_t metadataIndex = APRS_Telemetry_RX::kAnalogChannels + i;
                    channel["name"] = station.names[metadataIndex][0] == '\0'
                        ? "B" + String(i + 1) : station.names[metadataIndex].data();
                    const bool state = (station.digital & (1U << i)) != 0;
                    channel["state"] = state;
                    if (station.units[metadataIndex][0] != '\0') channel["label"] = station.units[metadataIndex].data();
                    if (station.hasBitSense) {
                        channel["sense"] = station.bitSense[i];
                        channel["active"] = state == station.bitSense[i];
                    }
                }
            }
        }

        String buffer;
        JSON_TEXT::serialize(data, buffer);
        request->send(200, "application/json", buffer);
    }

    // SD packet log download. ?file=old returns the rotated file; ?tail=N
    // returns only the last N bytes. The size is fixed when the request
    // starts; the file is read in chunks so the radio loop keeps logging.
    void handleSdLog(AsyncWebServerRequest *request) {
        if (Config.webadmin.active && !request->authenticate(Config.webadmin.username.c_str(), Config.webadmin.password.c_str()))
            return request->requestAuthentication();

        const bool previous = request->hasParam("file") && request->getParam("file")->value() == "old";
        size_t size = 0;
        if (!SD_Utils::logFileSize(previous, size)) {
            request->send(404, "text/plain", "SD log not available");
            return;
        }
        size_t start = 0;
        if (request->hasParam("tail")) {
            const size_t tail = strtoul(request->getParam("tail")->value().c_str(), nullptr, 10);
            if (tail < size) start = size - tail;
        }
        AsyncWebServerResponse* response = request->beginResponse("text/csv", size - start,
            [previous, start](uint8_t* buffer, size_t maxLen, size_t index) -> size_t {
                const size_t count = SD_Utils::readLog(previous, start + index, buffer, maxLen);
                return count == SD_Utils::READ_BUSY ? RESPONSE_TRY_AGAIN : count;
            });
        response->addHeader("Content-Disposition",
            previous ? "attachment; filename=aprs_rx.old.csv" : "attachment; filename=aprs_rx.csv");
        request->send(response);
    }

    void handleStations(AsyncWebServerRequest *request) {
        request->send(200, "application/json", MAP_Utils::getStationsJson());
    }

    void handleWriteConfiguration(AsyncWebServerRequest *request) {
        Serial.println("Got new Configuration Data from www");

        auto getParamStringSafe = [&](const String& name, const String& defaultValue = "") -> String {
            if (request->hasParam(name, true)) {
                return request->getParam(name, true)->value();
            }
            return defaultValue;
        };

        auto getParamIntSafe = [&](const String& name, int defaultValue = 0) -> int {
            if (request->hasParam(name, true)) {
                return request->getParam(name, true)->value().toInt();
            }
            return defaultValue;
        };

        auto getParamFloatSafe = [&](const String& name, float defaultValue = 0.0) -> float {
            if (request->hasParam(name, true)) {
                return request->getParam(name, true)->value().toFloat();
            }
            return defaultValue;
        };

        auto getParamDoubleSafe = [&](const String& name, double defaultValue = 0.0) -> double {
            if (request->hasParam(name, true)) {
                return request->getParam(name, true)->value().toDouble();
            }
            return defaultValue;
        };

        int networks = getParamIntSafe("wifi.APs");

        Config.wifiAPs = {};

        for (int i = 0; i < networks; i++) {
            WiFi_AP wifiap;
            wifiap.ssid                   = getParamStringSafe("wifi.AP." + String(i) + ".ssid");
            wifiap.password               = getParamStringSafe("wifi.AP." + String(i) + ".password");

            Config.wifiAPs.push_back(wifiap);
        }

        Config.startupDelay                 = getParamIntSafe("startupDelay", Config.startupDelay);

        Config.callsign                     = getParamStringSafe("callsign", Config.callsign);
        Config.tacticalCallsign             = getParamStringSafe("tacticalCallsign", Config.tacticalCallsign);
        if (Config.callsign.equalsIgnoreCase("undefined") || Config.callsign.equalsIgnoreCase("null")) {
            Config.callsign = "NOCALL-10";
        }
        if (Config.tacticalCallsign.equalsIgnoreCase("undefined") || Config.tacticalCallsign.equalsIgnoreCase("null")) {
            Config.tacticalCallsign = "";
        }
        Config.wifiAutoAP.enabled           = request->hasParam("wifi.autoAP.enabled", true);
        Config.wifiAutoAP.password          = getParamStringSafe("wifi.autoAP.password", Config.wifiAutoAP.password);
        Config.wifiAutoAP.timeout           = getParamIntSafe("wifi.autoAP.timeout", Config.wifiAutoAP.timeout);

        Config.aprs_is.active               = request->hasParam("aprs_is.active", true);
        if (Config.aprs_is.active) {
            Config.aprs_is.messagesToRF     = request->hasParam("aprs_is.messagesToRF", true);
            Config.aprs_is.objectsToRF      = request->hasParam("aprs_is.objectsToRF", true);
            Config.aprs_is.server           = getParamStringSafe("aprs_is.server", Config.aprs_is.server);
            Config.aprs_is.passcode         = getParamStringSafe("aprs_is.passcode", Config.aprs_is.passcode);
            Config.aprs_is.port             = getParamIntSafe("aprs_is.port", Config.aprs_is.port);
            Config.aprs_is.filter           = getParamStringSafe("aprs_is.filter", Config.aprs_is.filter);
        }

        Config.beacon.interval              = getParamIntSafe("beacon.interval", Config.beacon.interval);
        Config.beacon.sendViaAPRSIS         = request->hasParam("beacon.sendViaAPRSIS", true);
        Config.beacon.sendViaRF             = request->hasParam("beacon.sendViaRF", true);
        Config.beacon.beaconFreq            = getParamIntSafe("beacon.beaconFreq", Config.beacon.beaconFreq);
        Config.beacon.latitude              = getParamDoubleSafe("beacon.latitude", Config.beacon.latitude);
        Config.beacon.longitude             = getParamDoubleSafe("beacon.longitude", Config.beacon.longitude);
        Config.beacon.comment               = getParamStringSafe("beacon.comment", Config.beacon.comment);
        Config.beacon.overlay               = getParamStringSafe("beacon.overlay", Config.beacon.overlay);
        Config.beacon.symbol                = getParamStringSafe("beacon.symbol", Config.beacon.symbol);
        Config.beacon.path                  = getParamStringSafe("beacon.path", Config.beacon.path);

        Config.beacon.statusActive          = request->hasParam("beacon.statusActive", true);
        if (Config.beacon.statusActive) {
            Config.beacon.statusPacket      = getParamStringSafe("beacon.statusPacket", Config.beacon.statusPacket);
        }

        Config.beacon.gpsActive             = request->hasParam("beacon.gpsActive", true);
        Config.beacon.ambiguityLevel        = getParamIntSafe("beacon.ambiguityLevel", Config.beacon.ambiguityLevel);

        Config.personalNote                 = getParamStringSafe("personalNote", Config.personalNote);

        Config.blacklist                    = getParamStringSafe("blacklist", Config.blacklist);
        Config.rxtEnabled                   = request->hasParam("rxtEnabled", true);

        Config.digi.mode                    = getParamIntSafe("digi.mode", Config.digi.mode);
        Config.digi.ecoMode                 = getParamIntSafe("digi.ecoMode", Config.digi.ecoMode);
        Config.digi.backupDigiMode          = request->hasParam("digi.backupDigiMode", true);
        Config.digi.regionalAliases         = getParamStringSafe("digi.regionalAliases", Config.digi.regionalAliases);
        Config.digi.regionalAliases.trim();
        Config.digi.regionalAliases.toUpperCase();
        Config.digi.regionalMaxHops         = constrain(
            getParamIntSafe("digi.regionalMaxHops", Config.digi.regionalMaxHops), 1, 9);

        Config.loramodule.rxActive          = request->hasParam("lora.rxActive", true);
        Config.loramodule.rxFreq            = getParamIntSafe("lora.rxFreq", Config.loramodule.rxFreq);
        Config.loramodule.rxSpreadingFactor = getParamIntSafe("lora.rxSpreadingFactor", Config.loramodule.rxSpreadingFactor);
        Config.loramodule.rxCodingRate4     = getParamIntSafe("lora.rxCodingRate4", Config.loramodule.rxCodingRate4);
        Config.loramodule.rxSignalBandwidth = getParamIntSafe("lora.rxSignalBandwidth", Config.loramodule.rxSignalBandwidth);
        Config.loramodule.txActive          = request->hasParam("lora.txActive", true);
        Config.loramodule.txFreq            = getParamIntSafe("lora.txFreq", Config.loramodule.txFreq);
        Config.loramodule.txSpreadingFactor = getParamIntSafe("lora.txSpreadingFactor", Config.loramodule.txSpreadingFactor);
        Config.loramodule.txCodingRate4     = getParamIntSafe("lora.txCodingRate4", Config.loramodule.txCodingRate4);
        Config.loramodule.txSignalBandwidth = getParamIntSafe("lora.txSignalBandwidth", Config.loramodule.txSignalBandwidth);
        Config.loramodule.power             = LoRa_Utils::validPower(getParamIntSafe("lora.power", Config.loramodule.power));    // saved as the value the radio chip accepts
        Config.loramodule.txFormat          = getParamIntSafe("lora.txFormat", Config.loramodule.txFormat);
        if (Config.loramodule.txFormat < 0 || Config.loramodule.txFormat > 3) Config.loramodule.txFormat = 0;
        if (Config.loramodule.txActive)
            Config.loramodule.cadActive     = request->hasParam("lora.cadActive", true);

        Config.display.alwaysOn             = request->hasParam("display.alwaysOn", true);
        if (!Config.display.alwaysOn) {
            Config.display.timeout          = getParamIntSafe("display.timeout", Config.display.timeout);
        }
        Config.display.turn180              = request->hasParam("display.turn180", true);

        Config.battery.sendInternalVoltage          = request->hasParam("battery.sendInternalVoltage", true);
        Config.battery.monitorInternalVoltage       = request->hasParam("battery.monitorInternalVoltage", true);
        if (Config.battery.monitorInternalVoltage) {
            Config.battery.internalSleepVoltage     = getParamFloatSafe("battery.internalSleepVoltage", Config.battery.internalSleepVoltage);
        }

        Config.battery.sendExternalVoltage          = request->hasParam("battery.sendExternalVoltage", true);
        if (Config.battery.sendExternalVoltage) {
            Config.battery.useExternalI2CSensor     = request->hasParam("battery.useExternalI2CSensor", true);
        }
        if (Config.battery.sendExternalVoltage) {
            Config.battery.externalVoltagePin       = getParamIntSafe("battery.externalVoltagePin", Config.battery.externalVoltagePin);
            Config.battery.voltageDividerR1         = getParamFloatSafe("battery.voltageDividerR1", Config.battery.voltageDividerR1);
            Config.battery.voltageDividerR2         = getParamFloatSafe("battery.voltageDividerR2", Config.battery.voltageDividerR2);
        }
        Config.battery.monitorExternalVoltage       = request->hasParam("battery.monitorExternalVoltage", true);
        if (Config.battery.monitorExternalVoltage) {
            Config.battery.externalSleepVoltage     = getParamFloatSafe("battery.externalSleepVoltage", Config.battery.externalSleepVoltage);
        }
        Config.battery.sendVoltageAsTelemetry       = request->hasParam("battery.sendVoltageAsTelemetry", true);

        Config.wxsensor.active                      = request->hasParam("wxsensor.active", true);
        if (Config.wxsensor.active) {
            Config.wxsensor.heightCorrection        = getParamIntSafe("wxsensor.heightCorrection", Config.wxsensor.heightCorrection);
            Config.wxsensor.temperatureCorrection   = getParamFloatSafe("wxsensor.temperatureCorrection", Config.wxsensor.temperatureCorrection);
            Config.beacon.symbol = "_";
        }

        Config.syslog.active                    = request->hasParam("syslog.active", true);
        if (Config.syslog.active) {
            Config.syslog.server                = getParamStringSafe("syslog.server", Config.syslog.server);
            Config.syslog.port                  = getParamIntSafe("syslog.port", Config.syslog.port);
            Config.syslog.logBeaconOverTCPIP    = request->hasParam("syslog.logBeaconOverTCPIP", true);
        }

        Config.tnc.enableServer             = request->hasParam("tnc.enableServer", true);
        Config.tnc.enableSerial             = request->hasParam("tnc.enableSerial", true);
        Config.tnc.acceptOwn                = request->hasParam("tnc.acceptOwn", true);
        Config.tnc.aprsBridgeActive         = request->hasParam("tnc.aprsBridgeActive", true);
        Config.tnc.kissProtocol             = getParamStringSafe("tnc.kissProtocol", Config.tnc.kissProtocol ? "KISS" : "TNC2") != "TNC2";

        Config.mqtt.active                  = request->hasParam("mqtt.active", true);
        if (Config.mqtt.active) {
            Config.mqtt.server              = getParamStringSafe("mqtt.server", Config.mqtt.server);
            Config.mqtt.topic               = getParamStringSafe("mqtt.topic", Config.mqtt.topic);
            Config.mqtt.username            = getParamStringSafe("mqtt.username", Config.mqtt.username);
            Config.mqtt.password            = getParamStringSafe("mqtt.password", Config.mqtt.password);
            Config.mqtt.port                = getParamIntSafe("mqtt.port", Config.mqtt.port);
            Config.mqtt.beaconOverMqtt      = request->hasParam("mqtt.beaconOverMqtt", true);
        }

        Config.rebootMode                   = request->hasParam("other.rebootMode", true);
        if (Config.rebootMode) {
            Config.rebootModeTime           = getParamIntSafe("other.rebootModeTime", Config.rebootModeTime);
        }

        Config.ota.username                 = getParamStringSafe("ota.username", Config.ota.username);
        Config.ota.password                 = getParamStringSafe("ota.password", Config.ota.password);

        Config.webadmin.active              = request->hasParam("webadmin.active", true);
        if (Config.webadmin.active) {
            Config.webadmin.username        = getParamStringSafe("webadmin.username", Config.webadmin.username);
            Config.webadmin.password        = getParamStringSafe("webadmin.password", Config.webadmin.password);
        }

        Config.remoteManagement.managers    = getParamStringSafe("remoteManagement.managers", Config.remoteManagement.managers);
        Config.remoteManagement.rfOnly      = request->hasParam("remoteManagement.rfOnly", true);
        Config.remoteManagement.authController = getParamStringSafe(
            "remoteManagement.authController", Config.remoteManagement.authController);
        Config.remoteManagement.authController.trim();
        Config.remoteManagement.authController.toUpperCase();
        const bool clearAuth = request->hasParam("remoteManagement.authClear", true);
        if (!clearAuth && REMOTE_AUTH::configured() &&
            Config.remoteManagement.authController.length() == 0) {
            request->send(400, "text/plain", "Authenticated controller is required while a key is installed");
            return;
        }
        if (clearAuth) {
            if (!REMOTE_AUTH::clearSecret()) {
                request->send(500, "text/plain", "Could not clear remote authentication key");
                return;
            }
        } else if (request->hasParam("remoteManagement.authSecret", true)) {
            String secret = request->getParam("remoteManagement.authSecret", true)->value();
            secret.trim();
            if (secret.length() > 0) {
                if (Config.remoteManagement.authController.length() == 0) {
                    request->send(400, "text/plain", "Authenticated controller is required");
                    return;
                }
                if (!REMOTE_AUTH::setSecret(secret)) {
                    request->send(400, "text/plain", "Secret must be 32 bytes encoded as 43 Base64URL characters without padding");
                    return;
                }
            }
        }
#ifdef ENABLE_RF_ROUTE
        // Network route key for radio updates, installed with the station secret.
        if (request->hasParam("remoteManagement.routeKeyClear", true)) {
            if (!RF_ROUTE::clearNetworkKey()) {
                request->send(500, "text/plain", "Could not clear the route key");
                return;
            }
        } else if (request->hasParam("remoteManagement.routeKey", true)) {
            String routeKey = request->getParam("remoteManagement.routeKey", true)->value();
            routeKey.trim();
            const char* routeKeyError = routeKey.length() > 0 ? RF_ROUTE::replaceNetworkKey(routeKey.c_str()) : nullptr;
            if (routeKeyError) {
                request->send(400, "text/plain", routeKeyError);
                return;
            }
        }
#endif

        Config.ntp.server                  = getParamStringSafe("ntp.server", Config.ntp.server);
        Config.ntp.gmtCorrection            = getParamFloatSafe("ntp.gmtCorrection", Config.ntp.gmtCorrection);
        Config.ntp.timezone                 = getParamStringSafe("ntp.timezone", Config.ntp.timezone);
        Config.ntp.timezone.trim();

        Config.rememberStationTime          = getParamIntSafe("other.rememberStationTime", Config.rememberStationTime);

        bool saveSuccess = Config.writeFile();

        if (saveSuccess) {
            Serial.println("Configuration saved successfully");
            AsyncWebServerResponse *response = request->beginResponse(302, "text/html", "");
            response->addHeader("Location", "/?success=1");
            request->send(response);

            displayToggle(false);
            delay(500);
            ESP.restart();
        } else {
            Serial.println("Error saving configuration!");
            String errorPage = "<!DOCTYPE html><html><head><title>Error</title></head><body>";
            errorPage += "<h1>Configuration Error:</h1>";
            errorPage += "<p>Couldn't save new configuration. Please try again.</p>";
            errorPage += "<a href='/'>Back</a></body></html>";

            AsyncWebServerResponse *response = request->beginResponse(500, "text/html", errorPage);
            request->send(response);
        }
    }

    // Saves one key without the full settings save and its reboot; the keys
    // live in NVS and are read when used. Answers the new fingerprint.
    void handleSaveKey(AsyncWebServerRequest *request) {
        if (Config.webadmin.active && !request->authenticate(Config.webadmin.username.c_str(), Config.webadmin.password.c_str()))
            return request->requestAuthentication();
        if (!request->hasParam("kind", true) || !request->hasParam("key", true)) {
            request->send(400, "text/plain", "Missing key");
            return;
        }
        const String kind = request->getParam("kind", true)->value();
        String key = request->getParam("key", true)->value();
        key.trim();
        if (kind == "command") {
            if (Config.remoteManagement.authController.length() == 0) {
                request->send(400, "text/plain", "Save the Authorized Graywolf controller first");
                return;
            }
            if (!REMOTE_AUTH::setSecret(key)) {
                request->send(400, "text/plain", "Secret must be 32 bytes encoded as 43 Base64URL characters without padding");
                return;
            }
            request->send(200, "text/plain", REMOTE_AUTH::fingerprint());
            return;
        }
        if (kind == "route") {
            const char* error = RF_ROUTE::replaceNetworkKey(key.c_str());
            if (error) {
                request->send(400, "text/plain", error);
                return;
            }
            char fingerprint[7] = {};
            RF_ROUTE::networkKeyFingerprint(fingerprint);
            request->send(200, "text/plain", fingerprint);
            return;
        }
#ifdef ENABLE_RF_OTA
        // Signing key slot: "<key id>:<public key>" installs, "clear" removes.
        if (kind == "sign1" || kind == "sign2") {
            const unsigned slot = kind == "sign1" ? 0 : 1;
            if (key == "clear") {
                if (!OTA_SIGNING::clearKey(slot)) {
                    request->send(500, "text/plain", "Could not remove the signing key");
                    return;
                }
                request->send(200, "text/plain", "");
                return;
            }
            const int colon = key.indexOf(':');
            const long id = colon > 0 ? key.substring(0, colon).toInt() : 0;
            if (id < 1 || id > 255 || String(id) != key.substring(0, colon)) {
                request->send(400, "text/plain", "Key id must be 1-255");
                return;
            }
            const char* error = OTA_SIGNING::setKey(slot, uint8_t(id), key.substring(colon + 1));
            if (error) {
                request->send(400, "text/plain", error);
                return;
            }
            request->send(200, "text/plain", OTA_SIGNING::fingerprint(slot));
            return;
        }
        if (kind == "signPolicy") {
            if (key != "on" && key != "off") {
                request->send(400, "text/plain", "Policy must be on or off");
                return;
            }
            if (!OTA_SIGNING::setRequired(key == "on")) {
                request->send(500, "text/plain", "Could not save the signing policy");
                return;
            }
            request->send(200, "text/plain", key);
            return;
        }
#endif
        request->send(400, "text/plain", "Unknown key");
    }

    void handleAction(AsyncWebServerRequest *request) {
        String type = request->getParam("type", false)->value();

        if (type == "send-beacon") {
            lastBeaconTx = 0;

            request->send(200, "text/plain", "Beacon will be sent in a while");
        } else if (type == "reboot") {
            displayToggle(false);
            ESP.restart();
        } else {
            request->send(404, "text/plain", "Not Found");
        }
    }

    void handleStyle(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(200, "text/css", (const uint8_t*)web_style_css, web_style_css_len);
        response->addHeader("Content-Encoding", "gzip");
        request->send(response);
    }

    void handleScript(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(200, "text/javascript", (const uint8_t*)web_script_js, web_script_js_len);
        response->addHeader("Content-Encoding", "gzip");
        request->send(response);
    }

    void handleBootstrapStyle(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(200, "text/css", (const uint8_t*)web_bootstrap_css, web_bootstrap_css_len);
        response->addHeader("Content-Encoding", "gzip");
        response->addHeader("Cache-Control", "max-age=3600");
        request->send(response);
    }

    void handleBootstrapScript(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(200, "text/javascript", (const uint8_t*)web_bootstrap_js, web_bootstrap_js_len);
        response->addHeader("Content-Encoding", "gzip");
        response->addHeader("Cache-Control", "max-age=3600");
        request->send(response);
    }

    void handleLeafletStyle(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(200, "text/css", (const uint8_t*)web_leaflet_css, web_leaflet_css_len);
        response->addHeader("Content-Encoding", "gzip");
        response->addHeader("Cache-Control", "max-age=3600");
        request->send(response);
    }

    void handleLeafletScript(AsyncWebServerRequest *request) {
        AsyncWebServerResponse *response = request->beginResponse(200, "text/javascript", (const uint8_t*)web_leaflet_js, web_leaflet_js_len);
        response->addHeader("Content-Encoding", "gzip");
        response->addHeader("Cache-Control", "max-age=3600");
        request->send(response);
    }

    void setup() {
        if (Config.digi.ecoMode == 0 && networkManager->hasActiveInterface()) {  // no WiFi STA/AP or Ethernet started = no TCP/IP stack
            server.addMiddleware([](AsyncWebServerRequest* request,ArMiddlewareNext next) {
                if ((RF_OTA::busy() || RF_ROUTE::busy()) &&
                    (request->url().startsWith("/ota/") ||
                     request->method()==HTTP_POST)) {
                    request->send(409,"text/plain","Radio OTA session active");
                    return;
                }
                next();
            });
            RF_ROUTE::setupWeb(&server);
            server.on("/", HTTP_GET, handleHome);
            server.on("/status", HTTP_GET, handleStatus);
            server.on("/received-packets.json", HTTP_GET, handleReceivedPackets);
            server.on("/gnss.json", HTTP_GET, handleGnss);
            server.on("/calibrate-frequency", HTTP_POST, handleFrequencyCalibration);
            server.on("/rxt.json", HTTP_GET, handleRxtDashboard);
            server.on("/aprs-telemetry.json", HTTP_GET, handleAprsTelemetry);
            server.on("/api/v1/aprs/stream", HTTP_GET, APRS_JSON_Utils::handleStream);
            server.on("/api/v1/aprs/events", HTTP_GET, APRS_JSON_Utils::handleEvents);
            server.on("/stations.json", HTTP_GET, handleStations);
            server.on("/sd/log", HTTP_GET, handleSdLog);
            server.on("/configuration.json", HTTP_GET, handleReadConfiguration);
            server.on("/configuration.json", HTTP_POST, handleWriteConfiguration);
            server.on("/action", HTTP_POST, handleAction);
            server.on("/remote-key", HTTP_POST, handleSaveKey);
            server.on("/style.css", HTTP_GET, handleStyle);
            server.on("/script.js", HTTP_GET, handleScript);
            server.on("/bootstrap.css", HTTP_GET, handleBootstrapStyle);
            server.on("/bootstrap.js", HTTP_GET, handleBootstrapScript);
            server.on("/leaflet.css", HTTP_GET, handleLeafletStyle);
            server.on("/leaflet.js", HTTP_GET, handleLeafletScript);
            server.on("/favicon.png", HTTP_GET, handleFavicon);
            server.on("/aprs-symbols-24-0.png", HTTP_GET, handleAprsSymbols24Primary);
            server.on("/aprs-symbols-24-1.png", HTTP_GET, handleAprsSymbols24Alternate);
            server.on("/aprs-symbols-24-2.png", HTTP_GET, handleAprsSymbols24Overlay);

            OTA_Utils::setup(&server); // Include OTA Updater for WebServer

#ifdef LACF_RF_TEST
            LACF_Test::setupRoutes(&server);
#endif
            server.onNotFound(handleNotFound);

            server.begin();
        }
    }

}
